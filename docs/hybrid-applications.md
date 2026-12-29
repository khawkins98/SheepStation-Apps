# Building hybrid applications in SheepStation-Apps

**Status:** Hybrid `1.0` and `1.1` (double-buffered `HostShmSurface` surfaces and sanitized
diagnostics) and the `SHEEP-WEBVIEW v1.0` Host Service are merged on `main` across
`SheepStation` and `SheepStation-Apps` as opt-in targets. Ordinary suite builds remain on
[the existing build choices](start-here.md#2-choose-one-delivery-path).

A hybrid app is one classic Finder application. It contains a PowerPC interface and a portable
engine that SheepStation runs on the host. **Both halves belong to the same application team
in this repository.** A developer can change a tool, its engine operation and its tests in one
Apps pull request. Whether copied from a read-only disc or unpacked from a two-fork archive in
Mac OS 9, the user drags one icon to Applications, opens a layered project larger than the
application's classic `SIZE` memory partition, edits, undoes, saves an editable copy and
reopens it in the upstream modern editor without installing application-specific software on
the host.

## Two lanes: Hybrid Applications vs Host Services

SheepStation routes opt-in host-backed features through one shared `0xfe67`
`HostServiceRegistry`, while keeping two trust lanes strictly separate (see
`docs/planning/HOST-SERVICE-ARCHITECTURE.md` in SheepStation). Both lanes are also distinct
from *SheepStation Native Services*, which accelerate classic OS traps and drivers such as
Hosted OpenGL and QuickDraw 2D.

| Lane | Service and contract | Code origin | Trust model and policy store |
| --- | --- | --- | --- |
| **Lane A: Hybrid Applications** | `HybridHostService` (`Hybrid 1.0` / `1.1`) | Untrusted, guest-bundled portable WebAssembly compute carried inside a classic Finder `APPL` icon (`apps/SheepPhoto/`, `examples/BounceRust/`, `examples/ToneCheck/`, `examples/TypeCheck/`) | Seatbelt-sandboxed worker with zero host file, clipboard, or network access; gated by explicit per-digest or publisher host approval (`hybrid-approvals.json`) |
| **Lane B: Host Services (Host Capabilities)** | `WebViewHostService` (`SHEEP-WEBVIEW v1.0`) | Host-trusted native macOS helper processes owned by SheepStation rather than bundled in the guest app (`apps/SheepWeb/` over macOS `WKWebView`) | Isolated helper process over a Unix domain socket with peer-PID verification; opt-in by host user setting (`host-services.json`) |

Shared low-level plumbing (prefix dispatch, guest page validation, SHM surface scatter, and
bounded helper reaping) must never merge these two trust boundaries.

## Where changes go

Hybrid and host-service apps stay opt-in outside the default suite.

| Work | Home in SheepStation-Apps |
| --- | --- |
| Flagship hybrid editor | `apps/SheepPhoto/` (Hybrid `1.1` `HostShmSurface` photo editor, headless PhotoCraft `wasm32` engine, and internal `apps/SheepPhoto/ui/` shell) |
| Host-service browser | `apps/SheepWeb/` (Lane B `SHEEP-WEBVIEW v1.0` client driving macOS `WKWebView` via SheepStation's web helper) |
| Color filter, text utility, and Rust surface starter | `examples/ToneCheck/`, `examples/TypeCheck/`, and `examples/BounceRust/` (`#![no_std]` zero-crate Rust `wasm32-unknown-unknown` Hybrid `1.1` starter), each with its own PowerPC source, portable code, Rez resources and manifest |
| Shared guest API | `kit/SheepHybrid/` for cooperative discovery and session startup, central `SheepHybridPump()` event demultiplexing, streamed package and document transfers, bounded byte and optional tile replies, additive `1.1` surface and diagnostics helpers, cancellation, close, `SheepHybridMac.{h,c}` Classic Mac OS 9 transport adapter, and standalone `SheepHybridCanvas.{h,c}` 32-bit `GWorld` helper |
| Packaging | `tools/hybrid/` for manifest validation, `cfrg` 0 bounding, dynamic HFS disc sizing, package construction, optional `SHSG` v1 signing, module inspection and verification of the finished application |
| Verification | `tests/hybrid/` for pinned `1.0` package, wire and module ABI conformance cases (`contracts_v1_0/`), a simulated host, and `1.0`/`1.1` app tests (`test_bouncerust.py`, `test_sheepphoto_*`). Keep app-specific format checks and deterministic document generators with their app. |

See [`SDK-QUICKSTART.md`](SDK-QUICKSTART.md) for the standalone SDK packaging, signing and
verification workflow. Keep each app's source, build lockfiles and third-party notices in
its own directory, and keep unmodified upstream engine crates out of Git.

[SheepStation](https://github.com/khawkins98/SheepStation) owns the generic host interface,
broker, worker isolation, approval policy, emulator memory checks and guest launch harness.
It must be able to run a compatible new app without a code change. Keep editor operations,
filters, project parsers, icons and example applications here. Use
[SheepStation-Assets](artwork.md) for editable artwork as needed.

## Build one app independently

1. Follow [development conventions](development.md#boundaries). Start with a local adapter
   in ToneCheck for optional viewport tiles, then exercise plain byte replies in TypeCheck
   without allocating a viewport or `GWorld`. Extract only the common transport calls into
   SheepHybrid behind a small, event-loop-cooperative C surface (hiding package parsing,
   chunked memory transfers, protocol negotiation, credit-paced streams and retry tracking)
   so an author writes high-level calls such as `SheepOpenEngine` and `SheepSubmit` while
   [`LabKit` idle polling](../kit/SheepKit/LabKit.c) drains ready tiles within a bounded
   byte and tick slice per turn (returning an adaptive `WaitNextEvent` delay so a 12-tile
   800 × 600 viewport refreshes within budget without starving redraws or user cancellation,
   including during a first-use host approval prompt). Keep each app's operation codes and
   payloads private between its PowerPC UI and its module, and keep SheepHybrid optional so
   existing SheepKit clients acquire no runtime dependency.
2. Follow [SheepCount](first-app.md) for a small utility. For document-oriented apps, use the
   [document library](../CMakeLists.txt) and SheepEdit's activation, disposal and close
   checks. Stream document open, import, export and Save Copy in credit-paced chunks so
   files can exceed the guest `SIZE` partition and guest RAM (noting that maximum open
   project size in the worker remains bounded by its `wasm32` memory quota). Verify Save
   Copy leaves the source dirty and unattended Quit preserves edits.
3. Add opt-in Make and CMake targets, culminating in a single `make hybrid-app APP=<Name>`
   entry point for reference and third-party builds (passing `--wasm <path>` for any
   prebuilt module). Use the pinned
   [Retro68 image](../tools/retro68.lock) and a separately pinned engine toolchain.
   Materialize locked upstream sources and Rust crates explicitly, then compile with
   `--frozen --offline` from the prepared cache. Require no sibling checkout, Node
   installation on the user's Mac, Linux appliance or host app installer. Keep ordinary
   builds and `make test` independent of the optional engine toolchain.
4. Compile the module against the generic module ABI, verify its fixed exports (plus only the
   three benign LLVM/lld linker exports `__data_end`, `__heap_base`, and
   `__indirect_function_table`), zero arbitrary imports and memory limits, and embed it with the manifest. When appending a module to the
   data fork, bound `cfrg` 0 to the exact PEF byte length rather than `kWholeFork`. At runtime,
   `SheepHybridMac.{h,c}` encapsulates Gestalt probing, one cached 68k MixedMode
   `UniversalProcPtr` for `0xfe67` (released via `SheepHybridMacDispose()`), `'ShHM'` ID `128`
   loading, and locating the running application via `GetProcessInformation` (`processAppSpec`)
   to stream upload chunks with `FSpOpenDF` and `FSRead` through a small fixed buffer rather than
   `GetResource`, keeping the guest `SIZE` partition independent of engine size (targeted
   for acceptance up to a 128 MiB payload inside a 16 MiB guest partition: stage 0 tests CFM
   launch and bounded chunk streaming, stage 1 tests execution in the restricted worker, and
   both remain `UNMEASURED` until run). Guest-side `OPEN_CHUNK` does not re-hash the full PEF or
   Wasm payload; the host broker verifies both SHA-256 digests on `OPEN_COMMIT`. Use
   `SheepHybridPump()` with a caller-supplied buffer (up to 256 KiB for full tiles or
   >32 KiB replies) or the `*_Ex` tile/stream helpers to demultiplex interleaved `POLL`
   events through `SheepHybridEventHandlers` without dropping unrelated events (callback
   buffer pointers are transient and callbacks must not re-enter the pump). Track module
   and resource inputs so an engine-only
   edit rebuilds the APPL. Use [the fork inspector](../tools/warm.py), adapt
   [the disk builder pattern](../tools/first_app.py) from its fixed 4 MiB image to dynamic
   HFS sizing verified by [catalog.py](../tools/catalog.py), and investigate reusing the
   resource-fork identity, MacBinary II corruption, `Rez --depfile` and HFS volume checks
   from SheepStation [PR #211](https://github.com/khawkins98/SheepStation/pull/211). Extract
   the module again from the finished application and compare its digest with the build
   input. Verify the creator, both forks and a Finder copy. Put generated files under
   ignored build and output directories. Never commit disks, binaries or signing keys.
5. Keep example disks separate from [suite packaging](../tools/suite.py). Adding an editor
   to the suite, installer or update catalog needs a separate reviewed distribution decision.

## Runtime lessons for host-backed apps

### Modal `StillDown()` loops with Hybrid `1.1` `HostShmSurface`

Classic Mac pointer drags run inside modal `while (StillDown())` loops where `WaitNextEvent`
idle turns do not execute. Interactive Hybrid `1.1` apps backed by `HostShmSurface` should
not fall back to blocky QuickDraw `PenSize` previews or rely solely on idle-time
`SURFACE_ACQUIRE` polling.

- Stream coalesced incremental edits tagged with one per-drag undo key so Undo reverts the
  whole gesture.
- Submit `SURFACE_RENDER` and wait within a bounded tick budget for `SURFACE_ACQUIRE` to
  advance `last_seq` so each frame blits in step rather than lagging one frame behind.
- Call `SheepHybridCancel` if a mid-drag `OP_EXEC` (`SheepHybridPump`) wait times out (and
  reschedule a document inspect if revision sync may have drifted). `SURFACE_ACQUIRE` has no
  cancel call; break out immediately on acquire failure and fall back to idle retry.
- Sample the final `GetMouse` coordinate after `StillDown()` exits so the release endpoint
  is never lost.

### Forwarding Classic Mac OS 9 input to modern host engines

Mac OS 9 has no native mouse-wheel event (SDL3 emulates wheel ticks as synthetic ADB
`PageUp`/`PageDown` or arrow keys) and `WaitNextEvent` masks `keyUp` events by default.
Host-backed apps in either lane that forward input should:

- Route emulated scroll keys strictly through one path rather than double-firing both key
  forwarding and explicit scroll calls.
- Drain and coalesce bursty queued scroll keys with a bounded cap, stopping immediately on
  modifier keys (such as `cmdKey`) or mismatched key codes so shortcuts and direction
  reversals are never dropped.
- Throttle rapid synthetic `autoKey` wheel repeats so scrolling stops when the user stops.
- Send a paired synthetic key-up right after forwarded key presses or menu-shortcut keys so
  the host engine never sticks on a held key.

## Keep the two repositories compatible

SheepStation publishes three independently versioned platform contracts (the **package
format**, the **guest-to-broker wire definition** and the **generic worker-to-module
WebAssembly ABI**), along with limits and conformance fixtures for each. This repository
pins a reviewed `1.0` snapshot of all three (`tests/hybrid/contracts_v1_0/PIN.json`) with
source revision and digests, running the same valid, malformed and unsupported-version
fixtures against `tools/hybrid/`, `kit/SheepHybrid/` and the simulated host. Do not depend
on a moving branch or read files from a neighboring worktree in the build.

New hybrid applications ship and update here (or in third-party repositories) without
modifying SheepStation.

An app-only change stays here. For a new host feature or contract capability, land the
compatible host addition first, update the pin here in a separate review, then use the
feature after negotiation. Test the previous supported runtime and the proposed one. A
missing optional capability disables its command. Missing required support must produce a
safe compatibility message before private dispatch. Host approval lives in host-owned state
outside both builds, so a rebuilt application with a new digest can be approved and tested
on an unchanged SheepStation binary.

## Acceptance and handoff

Run `make test`, the affected opt-in build and its host checks. Rebuild from a clean Apps
archive with the pinned dependencies. Test a module-only change against the same emulator
binary and verify that the changed behavior follows the icon. Re-run the unmodified second
app. Require a fresh approval for changed executable content. At stage 5, verify that an
independent developer can build and update a functioning third application in a **separate
standalone repository** consuming only a published `1.0` SDK snapshot (`SheepHybrid`,
`tools/hybrid/` and these instructions), without changing SheepStation or building inside
the SheepStation-Apps tree.

Follow [guest checks](regression.md#guest-checks) on a private Mac OS 9.2.2 clone. Copy both
examples from read-only media, eject, launch and quit them independently, then restart.
For the editor, stream-open a layered project larger than the application's `SIZE` partition,
change opacity, paint, undo, redo and stream-save a copy. Reopen upstream and check editable
structure and pixels. Test a failed save and a worker disconnect with unsaved edits. Follow
[the handoff format](start-here.md#4-leave-the-next-person-a-record) and update SheepStation's
living cross-repository status and integration record (`docs/dev/HYBRID-STATUS.md` and
`docs/dev/hybrid-integration.yaml`) with both repository revisions, all three contract
versions and snapshot digests, engine pin, toolchains, module, fork and disk digests, host
build ID, guest arm, boot verdicts and `UNMEASURED` steps.

The companion architecture proposal is `docs/planning/HYBRID-APPLICATIONS.md` in SheepStation.
It owns the cross-repository roadmap, release criteria, trust model and runtime lifecycle.
This guide owns the Apps layout, SDK ergonomics and contributor workflow.
