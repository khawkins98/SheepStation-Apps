# PowerPC suite candidate 02

15 December 2026 · [Rollout tracker](https://github.com/khawkins98/SheepStation-Apps/issues/1) · local evaluation

## Identity and reproduction

The extended disc came from Apps revision `66c6ae781ae167b8485426cddabbafd6dc898835`. The [toolchain](../tools/retro68.lock) and optional [Classic SDK](../tools/classic-sdk.lock) are pinned. The [artwork trial](artwork.md) uses Assets revision `a23d1b54bd51ef005bc4918a74920b378fae043d`.

- Extended disc SHA-256 `a1155f64214a16a539691f2fdef67ab0474e53f5efa52e81a789d6ab1583e07d`
- Extended manifest SHA-256 `60824ca8aa2db424f62bd17397f957e284851d7024b7d28c854fbf9bd88c956d`

Follow the [build guide](../README.md). A fresh local clone reproduced the application data and resource forks, creator codes, types and flags for all 15 apps. HFS readback checked these fields and the five WAV/package payloads before wrapping the partition map. A copied disc with two altered bytes failed the manifest check. The default 14-app package also passed assembly and verification. Only the extended suite was guest-tested here. The test helper and long WAV live on separate diagnostic media produced by `python3 tests/media.py` after packaging.

## Guest results

SheepStation, Mac OS 9.2.2, ROM v02.28, 256 MiB, networking disabled, no Unix share. Separate writable lab disks for Platinum and Kaleidoscope Onyx. Three boots reached authentic guest shutdown with only the expected initialization changes to the system error word. Screens, PCM and logs remain local in the Orchestra evidence directory. Physical PowerPC hardware remains unmeasured.

### Platinum

CueSheet opened a typed score from Finder, exposed its dictionary, remembered Hold across launches and accepted a Finder WAV drop after fixing handler registration on its actual window. Command-H toggles Hold. Command-1 through Command-3 open recent scores by path. Moved files can require manual reopening. The [earlier candidate](candidate-01.md) covers additional editing, recovery and automation tests on both appearances.

Two complete [long streams](stream.md) each matched 793,917 stereo frames at 44.1 kHz, including the final partial buffer. Two of five initial short Stop trials contained inserted silence of 1,024 and 10,240 frames at the first 32,768-frame boundary. All five repeat trials were continuous until Stop. Both slots start prefilled. The source of the inserted silence is unresolved.

The distance from the PCM file length around Escape submission to the last nonzero frame gave median bounds of 26–49 ms initially and about 26 ms on repeat. File buffering, VNC delivery and the audio driver separate this proxy from audible latency. Do not rely on these measurements for live performance. Next, timestamp input and output on a common clock, compare guest queue state against driver delivery, and repeat under controlled host load.

### Onyx after Finder copy and eject

| Workflow | Observed result |
| --- | --- |
| CueSheet | Two Go presses produced one exact 352,800-frame Bell. Hold remained readable on a contrasting light strip. |
| SheepMonitor | Process list and memory fields rendered. Finder showed the custom monitor icon. |
| SheepShell and ScriptDeck | Ran df -h. Compiled and ran FolderReport through Apple Events. It returned 20 children, 1,734,221 data bytes, 12,218 resource bytes and zero unknown sizes. |
| SheepDisk and Scout | Switched to data-fork treemap. Scout found eight matches for sheep. |
| PressCheck and PressView | Exported 33 entries, opened through Navigation Services, paged to row 33 and marked WaveDeck as a favorite. |
| SheepEdit | Opened the export and jumped to line five. Search highlighting needs a separate assertion. |
| WaveDeck | Generated a 176,400-frame stereo tone and observed playback progress. No independent PCM comparison for this app. |
| SheepFetch | Rejected the report as a malformed list. Network transfer and checksum recovery need a controlled online fixture. |
| SheepCommander | Verified a SheepMonitor copy including forks and Finder metadata. Repeating the copy preserved the existing file. |
| SheepArchive | Packed, verified and restored PressCheck to another folder. Stored SHA-256 matched. |
| SheepPkg | Installed Monitor 1, upgraded to 2 with receipt and rolled back to 1 in an empty test target. |
| TimeCapsule | Staged version 2, quit, recovered after relaunch and restored version 1. Three journal entries remained. |

## Development judgment

Keep Retro68 and SheepKit as the default. The native tools shared dialogs and commands and inherited the dark window treatment. PressView justified the extra SDK work for its tabs, favorites and details. Its light interior remains visually distinct on Onyx, and a pinned patch and Swift generation step add maintenance. Scout also retains a light custom surface. Check high contrast, disabled labels, small screens and keyboard focus before standardizing additional controls. CodeWarrior remains optional.

Repeat the complete suite on Platinum, verify Finder reveal and cancellation on a deeper tree, and stress interruption during real writes on throwaway volumes. Review licensing, asset availability and distribution automation before any release. No remote asset dependency, emulator integration, publication or merge is part of this candidate.
