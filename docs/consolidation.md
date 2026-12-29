# What to carry forward

15 December 2026 · Local review of issue 1 in the original Apps tracker and [SheepStation #111](https://github.com/khawkins98/SheepStation/issues/111). Both issues remain open. This page maps evidence to the two checklists before any tracker edits or release review.

## SheepStation system profile, 15 December 2026

We agreed to work toward automatic runtime updates for new Macs through
Setup Guest Tools. The [combined trial](shelf.md) passed in both installation orders on
Platinum. Combined Onyx and automatic recovery remain open. Today's setup behavior is unchanged.

| Setup choice | Intended behavior |
| --- | --- |
| Recommended | Preselect for new Macs once validated. Install Guest Tools and approved AppleScript 1.8.3 and CarbonLib 1.6.1 updates, apply recommended settings, restart as needed and verify the loaded versions. Offer the application suite separately. |
| Original Mac OS 9 | Leave the installed system untouched. Keep this as the compatibility baseline. |
| Custom | Let the owner choose individual updates and settings. |

For existing Macs, offer the profile through Guest Tools with explicit
approval. Record a profile version and per-component results. Skip equal or
newer versions and preserve URL Access 2.5 and Open Transport 2.7.9 on our
stock image. If an update is unavailable, show what remains pending and
allow setup to finish. Keep the apps usable on a standalone Mac with
AppleScript 1.6 and CarbonLib 1.5.

### Next milestone for combined installation testing

1. Start with three independent copies of one clean Mac OS 9.2.2 installation.
   Keep one stock. Install AppleScript first on one copy and CarbonLib first
   on the other. Honor installer prompts and requested restarts. Keep Apple
   software private until the source, distribution terms and consent flow
   have been established.
2. Cold boot each copy. Verify the loaded runtimes, including a build-specific
   Carbon check since 1.6 and 1.6.1 report the same Gestalt value. Exercise
   ScriptDeck's SheepShell folder report, a populated Carbon Data Browser
   with sorting and keyboard selection, and Guest Tools. Repeat under Platinum
   and Kaleidoscope Onyx. Record results and screenshots for each order.
3. Interrupt setup between updates on a disposable copy. Verify recovery,
   restoration of the previous system and a second run without duplicate
   installs or downgrades. Test missing media and declined prompts.
4. Choose the simplest reliable sequence only after those checks pass.
   Prototype it in Setup Guest Tools and retain a manual fallback. If only
   one update qualifies, evaluate it independently before enabling it.

See the [runtime trials](runtime-lab.md), [Carbon build comparison](carbon-161.md) and [Depot recovery tests](depot.md).

## Disk usage milestone

See the [original disk workflow](disk-usage.md) and [Phase B2 investigations and measurements](investigations.md). The following describes the starting point and acceptance criteria.

The original proposal started with SheepShell. CueSheet gave us a harder installation test because a playable show needs the application, audio and working paths. The family migration then showed that several apps answer the same question differently. Return to that first user story now.

- [SheepShell](../apps/SheepShell/Engine.c) performs synchronous scans capped at 256 visits and depth eight. [SheepDisk](../apps/SheepDisk/) yields and supports cancellation, with 2,048 slots including the root and 32 directory frames. Start with its traversal behavior. Agree on a shared result format before moving code.
- Keep the existing [folder event](../apps/SheepShell/FolderEvents.h) and ScriptDeck example compatible. They report direct children and reject oversize requests. Give recursive reports their own explicit operation. Keep logical data and resource lengths separate, label allocated space separately if available, count unknowns and distinguish complete, cancelled and partial results.
- Construct a deterministic tree with over 256 entries and depth beyond eight, a resource-heavy application, duplicate leaf names, spaces, a literal slash, an empty file and aliases. Record expected totals from the fixture inputs independently of SheepKit. Count alias files without descending into their targets.
- Drop the folder into SheepShell, run du, open the same folder in SheepDisk, reveal the largest item in Finder and rerun the saved report through ScriptDeck after relaunch. Check both fork totals against the fixture, then cancel, retry and force a limit. Never show a partial total as complete. Compare Finder Get Info using the same byte definition.
- Pass with one installed image offline on Platinum and Onyx after eject. Keep the report usable with no host services. Collect timing, keyboard behavior and screenshots alongside the [regression record](regression.md). Hardware needs its own run.

## Consolidation check

At `f90c71d014000df60b0d92d71e61f412c3e0a54b`, two clean default builds matched application forks, Finder metadata and generated clip hashes. Both rejected modified copies and verified 16 CueSheet and 9 SheepMonitor icon resources. The compiler probe reproduced the expected stock PPC diagnostic. The retained extended candidate also rejected a changed image, application and manifest. This was a host run. The guest results below belong to the named candidates.

## Tracker reconciliation

### Apps #1

| First milestone item | Evidence and remaining work |
| --- | --- |
| Clean rebuilds | [Candidate 01](candidate-01.md) matched both forks, flags and three generated WAVs. Dates and MacBinary header CRCs can differ. [Candidate 02](candidate-02.md) reproduced 15 app payloads. |
| Staging, layout and corruption | Explicit inventory, HFS readback and optical partition map worked. Bare HFS alone prompted initialization in the guest. Keep the wrapper and negative tests. |
| Standalone install and documents | Candidate 01 ran after Finder copy and eject on both appearances. Platinum covered missing media and Apple Events. A deliberate destination volume rename and equivalent Onyx recovery need explicit witnesses. |
| Playback and Stop | Candidate 01 passed repeated Go and short Stop on both themes. Candidate 02 added streaming and exposed intermittent silence. Preserve both outcomes. |
| Documentation and follow-ups | [Build](../README.md), [family guide](family.md) and [regression steps](regression.md) are local. Link follow-up work when updating the tracker. Leave closure pending. |

### SheepStation #111

| Rollout item | Decision |
| --- | --- |
| Standalone source and migration | Local feature branch builds with pinned Retro68. Use the [migration checklist](regression.md#application-migration) for each application. Keep test helpers off the distribution disc. |
| Artwork | [Selective LFS](artwork.md) reproduced 34 masters from the pinned local sibling and rejected missing inputs. A hosted submodule, cold fetch from the remote and redistribution review remain open. Avoid a gitlink to an unpublished object. |
| Integration | Keep SheepStation, SheepStation-Apps and SheepStation-Assets as siblings. Build in Apps, then give an isolated guest the verified disc. The emulator checkout needs no new dependency for this manual workflow. |
| Distribution | Local HFS, MacBinary and checksums exist. Version tag, artwork identity in release metadata, reviewed licensing, optional pinned emulator bundle, offline cache rejection, Apps-disabled build and emulator gates remain open. Keep Guest Tools independent. No tag or publication in this pass. |

## Decisions worth retaining

**Retro68 and SheepKit.** The original pinned PPC headers declared TEGetPoint as a scalar. A four-byte Point still has a different return convention. The stock scalar path quit in the lab. The [earlier local override](https://github.com/khawkins98/SheepStation-Apps/blob/3f8f5358cfce67f7f7c5e34150e25d87b453d211/kit/SheepKit/ToolboxPPC.h) agreed with CodeWarrior at offsets 0, 2 and 5. The [fixture](../tests/tegetpoint.c) checks declarations only. Before offering a patch, recheck the [Multiversal generator](https://github.com/autc04/multiversal/blob/9249fbaa8692df8ab2079fb66dd7fac90c4572cc/cincludes.rb#L275-L282), regenerate both targets, preserve 68K and Executor behavior and retest wrapped, empty and edited text without the override. Retain the independent Navigation Services layout checks.

**CodeWarrior and StudioLink.** Keep as an optional diagnostic comparison. Ten warm two-file parser builds had median times of 1.363 seconds to verified build and 1.544 seconds to runtime confirmation, including preflight. Those timings exclude editing, cold setup and full application builds. Studio/ops/cw.py imports CWBridge/bridge.py from the earlier experiment. The prototype assumes a particular private project, slot and trusted local share. Verify the target and dirty editor state manually. After a staged timeout inspect the previous sources before retrying. Port only after addressing target verification, resources and recovery.

**Code Beige and Classic SDK.** Retain [PressView](../apps/PressView/) for adaptive layouts, tabs and report browsing. Check long names and narrow windows on both themes before promoting any patterns. Swift generation and a pinned compatibility patch remain optional. Compare a real layout change with SheepKit before expanding this dependency.

## Independent follow-ups

1. **CueSheet reliability.** Keep both early gaps and the gap-free repeat. Correlate input and PCM on one clock under controlled load. Avoid claims about speaker latency or live performance until measured.
2. **Data integrity.** Exercise interrupted writes, rollback and a controlled SheepFetch checksum failure followed by recovery. Retest SheepEdit search highlighting and PressCheck changes limited to resource forks.
3. **Design.** See the [Finder inventory, shared design and guest evidence](artwork.md#phase-5-shared-design-language). Review remaining specialized windows and non-default fonts before extending common styles. About boxes, Balloon Help and Apple Help remain proposals.
4. **Host enhancements.** See [native ATA information and optional report delivery](native-station.md) for signature tests, withdrawal and local fallback. Keep the older shared-folder publisher read-only. Keep real PowerPC tests separate from emulation.
