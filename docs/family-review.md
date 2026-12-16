# Managed family review, 16 December 2026

**Keep the fourteen tools in private testing. Prioritize user files surviving an upgrade before adding more applications.** The strongest jobs combine two tools. SheepShell hands a measured tree to SheepDisk. PressCheck sends an independent fork report to PressView. CueSheet gives playback a purpose beyond a player demo.

Scope is the managed update disc at Apps `6bb59bd` and Assets `24da4fb`. SheepPkg is the manager and Sheep Update opens its panel. Neither counts as one of the fourteen offers. The [standalone suite](../tools/suite.py) has a different inventory, including manual SheepPkg, a practice Monitor and optional PressView. The [managed catalog](../updates/catalog.py) has 16 packages because it also carries the two historical Monitor builds for Vault.

**Follow-up.** [ScriptDeck 3](family.md#rehearsal-and-recovery) now writes new scripts outside Installed. The [upgrade trial](updates.md#native-family-update) verified eight files through rollback and reinstallation. The [Phase C inbox](depot.md#try-it-safely) pairs SheepFetch 3 with a matching SheepPkg and keeps manual installs separate. The original findings below still apply to older copies.

## Release priorities

1. **Keep user work outside versioned application folders.** In a fresh clone of the fully upgraded 9.2.2 guest, Command-N created Rehearsal.scpt beside ScriptDeck 2. After rollback to 1 and reinstalling 2, the active folder held only the program and receipt. The 1,034-byte compiled script was found under Retained 00000f1b. [Promotion](../kit/SheepKit/Install.h) rotates entire directories. The manager correctly verified the apps while the script became hard to find. A normal upgrade can likewise move adjacent documents into Previous. Keep backups. Until addressed, copy scripts and downloads to a separate working folder before changing versions.
2. **Make the SheepFetch handoff explicit.** [Fetch](../apps/SheepFetch/Fetch.c) and [manual SheepPkg](../apps/SheepPkg/Packages.c) in the reviewed build both used [app-relative Packages](../kit/SheepKit/Depot.h). The same-folder Depot exercise works. Managed SheepFetch lives under Installed/SheepFetch, while the manager lives two levels above. Its Command-H can therefore show the manager's catalog instead of the newly downloaded package. This is a source and layout finding. No managed network download was tested. Offer a separate user-selected inbox, keep it distinct from the pinned update catalog and show the actual path and trust requirements.
3. **Make the first useful action obvious.** Offer a writable workspace via the existing folder chooser for generated scripts, downloads and archive restores. Retain the standalone path. On cancellation create nothing. On older installations offer a Finder reveal of the displaced folder and a conflict-safe copy. Never silently replace a user's file. Keep script execution and package installation explicit.
4. **Test themes separately from size.** The primary pairs were 1024 by 768 Platinum and 640 by 480 Onyx. Repeat compact Platinum and large Onyx on the same packages. Check keyboard focus, inactive selection, truncated labels, the control strip and the registration reminder. Collect repeated timings on the same input before ranking latency.

The next acceptance test should create a script and a download, upgrade, roll back, reinstall and reopen both at the same chosen paths. Include an existing same-name file, a read-only destination, a cancelled choice and a detached inbox. Compare both forks before and after. Keep the current receipt and rollback checks.

## Application scorecard

Scores are review judgments for the named task. Usefulness 3 means a repeatable everyday job, 2 a bounded specialist job, 1 primarily a demonstration. UI 3 means a clear task-specific view, 2 a usable view with a discovery or density issue, 1 a blocked main action. Interaction reports observed behavior or a code boundary, without comparative timing claims. Effort estimates the next change from the implementation and dependencies. See [controls and limits](family.md).

| Application | Use | UI | Interaction and evidence | Next investment | Effort |
|---|---|---|---|---|---|
| SheepShell | 3 | 3 | Local commands and map handoff worked. The console retains the log. | Make common folder commands discoverable from the prompt. | Low |
| SheepDisk | 3 | 3 | Tree scan, fork filtering, cancellation and reveal give visible feedback. | Improve tiny tile labels and make partial results unmistakable. | Medium |
| SheepCommander | 3 | 2 | Independent scrolling and byte verification exposed an equal-size mismatch. | Show size match and verified equality as distinct persistent states. | Medium |
| SheepArchive | 3 | 3 | A two-fork round trip succeeded. A duplicate restore preserved the original. | Ask for a safe restore destination on first use. | Medium |
| Scout | 2 | 3 | Quick channel switches, empty results and reveal worked in one folder. | Surface the 256-entry boundary before considering recursive indexing. | Low |
| SheepEdit | 2 | 3 | Find and line jump followed source lines across wrapping. | Explain the 24 KiB MacRoman boundary before opening a file. | Low |
| ScriptDeck | 2 | 2 | Paged a result without rerunning. Recovered from simulated component absence. | Fix sample storage first. Show the script location before Run. | Medium |
| SheepMonitor | 2 | 3 | Pause, step, sort and export worked. The sampling target is one second. | Keep partition size distinct from used memory. Add snapshot comparison only on demand. | Medium |
| SheepFetch | 2 | 2 | Local Depot import rejected one changed byte and recovered. | Fix managed inbox discovery before further transport work. | High |
| WaveDeck | 2 | 3 | PCM tone and clip progress were visible with dummy audio. | Verify real output and late refills alongside CueSheet. | Medium |
| CueSheet | 3 | 3 | Five sampled frames retained the waveform. Notes and reordered cues survived export. | Test a relocated show and missing links on a real sound device. | Medium |
| PressCheck | 3 | 3 | Found a resource-only edit in 39 entries. Both guest reports matched 74 fork hashes each. | Warn when a report exceeds the companion viewer limits. | Medium |
| PressView | 2 | 2 | Cross-page favorites kept distinct paths. Invalid input preserved selection. | Align reader limits and improve busy feedback on large reports. | High |
| TimeCapsule | 1 | 2 | Relaunch recovered a staged install. Six journal entries verified. | Keep as a practice and recovery fixture. Label that role in Discover. | Low |

Scout, Commander and Edit favor system conventions. WaveDeck and CueSheet benefit from purpose-built instruments. The two audio displays need listening tests. PressCheck and PressView cover file handoff only. Printer output, physical PowerPC Macs and human usability studies remain unmeasured.

## Shared code and developer experience

- Thirteen managed apps use [Family.h](../kit/SheepKit/Family.h) and LabKit. Twelve use the sized window helper. WaveDeck already fits at 568 by 337. PressView uses ClassicUI with four native buttons and a mostly light interior on Onyx. Keep its adaptive table and tabs as a comparison.
- Share a folder-selection policy and location display first. Reuse [fork operations](../kit/SheepKit/Forks.h), [transfer checks](../kit/SheepKit/Transfer.h), [save dialogs](../kit/SheepKit/LabSave.h) and system selection colors. Keep task-specific meters and the audio callback code separate from generic controls. Reuse the same manifest definition in the print writer and reader before increasing limits. The writer allows 4,096 current entries plus removals. The viewer allows 4,096 rows total and 1,000,000 bytes.
- Keep host Retro68 and SheepKit as the default. Use Classic SDK and the Code Beige workflow selectively where adaptive lists and tabs justify the extra SDK, Swift and patch maintenance. PressView still compiles with Retro68. The GUI editor was not evaluated in this pass.
- Keep CodeWarrior 8 optional for a compiler comparison or guest debugging. The earlier ForkScope bridge measured a 0.917-second median from Compile to verified receipt over three warm successes, excluding staging and a 1.25-second delay. It also exposed wrong-project and stale-output failures. The [host print wrapper](development.md#build-and-launch-a-print-trial) took about 104 seconds for one build, catalog check, fixture creation and emulator launch. These timings have different boundaries. Compare edit through a visible changed result on the same app, including a deliberate error and a repeat of an unchanged build.
- Regression checks passed on the reviewed builds. Five sequential upgrades ended with 14 current versions, 14 previous copies and one retained copy. After the additional ScriptDeck rollback and reinstall all 30 receipts and 60 application forks matched. That evidence covers application integrity. Track document continuity independently.

## Decision

Develop the file utilities and CueSheet first after the storage fix. Keep the print pair together for the next cross-app trial. Hold TimeCapsule as a training tool, keep SheepFetch focused on verified transfers and defer another compiler migration. The next milestone is a small managed-workspace trial on disposable guests followed by a repeatable same-job developer benchmark.
