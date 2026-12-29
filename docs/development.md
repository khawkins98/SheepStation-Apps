# Development conventions

Read the [Mac OS 9 design principles](mac-os-9-design.md) for the behaviors
people expect from a classic Macintosh application. Use the
[SheepStation design system](application-design.md) to choose components and review the result.

Start with the [first app](first-app.md) or [choose a build](start-here.md).
Keep the [migration checklist](regression.md#application-migration) handy
when taking a utility into the suite.

## Boundaries

Keep source, authored resources and format checks with each app under
`apps/`. SheepKit retains the LabKit API. Both CMake libraries compile
[the same event loop](../kit/SheepKit/LabKit.c). Choose one.

- For a utility link [LabKit](../family.cmake). Use [SheepCount](../examples/SheepCount/SheepCount.c)
  for menu dispatch, native controls and repainting.
- For a document editor link [SheepKit](../CMakeLists.txt). This enables
  `LAB_DOCUMENT`. Implement `LabMayClose(int interactive)`, `LabDocumentActivate` and
  `LabDocumentDispose` as in [SheepEdit](../apps/SheepEdit/Editor.c).
  Pass zero for a Quit Apple event. Refuse unattended loss of dirty work.
  For interactive commands, ask once before replacing the document. Keep
  the dirty flag until a successful save or replacement. Test cancellation
  through every quit path before disposing the document.

Keep new abstractions local until a second caller demonstrates the need.
For write operations, exercise [ownership and replacement checks](start-here.md#write-safety-regression-checks).

For a conventional utility, `family_app(Name Source Code)` in
[family.cmake](../family.cmake) uses `apps/Name/Source.c`,
`apps/Name/Icons.r`, Standard.r and a four-byte creator. It selects the
document library only for SheepEdit. Use `add_application` directly for
a different resource layout, a new document app or an isolated experiment.
The locked Retro68 fork gives each target separate resource outputs and tracks
nested Rez includes. Reference the original `.r` files directly; no renamed
copies or flattened includes are needed. Keep [generated artwork](artwork.md)
in Apps so ordinary builds need no LFS download.

The pinned compiler supplies the public `Point` result for
`TEGetPoint`; include the ordinary Multiversal headers. The declaration probe
checks C and C++ on both 68K and PowerPC without an application override.
[LabSave.h](../kit/SheepKit/LabSave.h) retains the Navigation layout checks and
separate reply storage until its classic contract is established. Retest text
geometry and editor navigation when updating the compiler. Run `make toolchain` to build the locked fork locally. Clean the build tree
when switching toolchain revisions so CMake cannot reuse older objects.

Appearance functions, theme constants and control-data access also come from
the generated interfaces. The classic control-data interface takes `Ptr`;
pass tab metadata with an explicit byte-pointer cast. These bindings use CFM
and do not establish availability on every classic system version.

## UI baseline

- [Choose which tools stay visible](classic-practice.md#decide-which-tools-stay-visible) for the work people repeat. Include a fully equipped late Mac OS 9 layout in design reviews of professional tools.
- Use standard controls, menus, keyboard equivalents and Navigation Services. Check focus, activation, modified state and quit behavior.
- In CueSheet, keep both cue names and numbers visible. Distinguish armed from playing with labels as well as color. Ignore a second Go during playback. Stop must remain available while editing.
- In Platinum and Onyx, inspect both native surfaces and the fixed light custom content. Test long notes, keyboard-only operation and file cancellation.
- Store small authored resources with the application. Introduce an optional pinned artwork checkout only when an illustrated target needs it. Require source, license and conversion provenance. Keep large captures, guest media, compiled output and proprietary development files outside Git.

For a first scriptable utility, follow [the recording exercise](recordable-first.md).

## Choose the tool for the task

| Status | Use |
| --- | --- |
| Default | Pinned Retro68 PowerPC build, host tests, verified optical media and Finder copy. [Local Apple Events](recordable-views.md) work in participating apps without a host bridge. |
| Optional | [LaunchAPPL](#shortening-the-build-and-launch-cycle) shortens the edit cycle with a dedicated scratch share. [CodeWarrior](#phase-c-forkscope-comparison) is a private debugger or comparison build. PressView uses the pinned Classic SDK with Swift and Retro68. [Native Rust PowerPC](rust-ppc.md) (`make first-app-rust`) adds an opt-in `#![no_std]` Rust build targeting `powerpc-ibm-aix` (`tools/rust-ppc.lock`), keeping ordinary C builds independent of Rust. |
| Experimental | [SheepOverview](sheep-overview.md) requires cooperating apps for document switching. Treat AppleBridge remote control and host window gestures as separate lab work. No server, host integration or gesture support is assumed here. REALbasic trials use expiring demo builds. |

Keep IDE files and launch helpers off user media. Verify an edited build
with a visible title change and a data fork digest. A failed compile can
leave a previous executable intact. Keep the private StudioLink prototype
isolated until paths, stationery and project assumptions are portable.
[Candidate 02](candidate-02.md) records earlier coverage of audio, timing
and failure handling.

## Build and launch a print trial

**Maintainer lab only.** The following print wrapper and fixtures live outside Apps.

[Cam Henlin’s Retro68 guide](https://henlin.net/2021/12/03/a-simplified-guide-to-development-using-retro68-and-pce-macplus/) combines a build and emulator launch, configures editor includes and sends diagnostics to a host log through an emulated serial port. The guide targets a 68K Mac Plus. Our local print trial adapts the launch pattern to the pinned PowerPC tools and an isolated SheepStation guest.

The maintainer-only UpdateLab wrapper lives outside Git alongside its fixtures. From UpdateLab, run `bash Press/run.sh dayProof01` with a fresh name beginning with day or dark. It rebuilds the extended catalog including PressView, makes a new print disc, rebuilds the emulator and boots the named disposable clone using slot 11. It leaves Finder interaction and app launch to the tester. The script depends on the local boot template, SDK checkout, owned base disks and configured Engine. For a portable build, follow the [managed build instructions](start-here.md#2-choose-one-delivery-path). Supply both the pinned Classic SDK and materialized Assets previews.

Prefer the pinned toolchain headers for editor navigation. Keep serial tracing out of shipping apps since a real Macintosh may have a printer attached. The trial uses a host build log, guest screenshots and offline inspection after shutdown. It adds no guest serial output or debugger.

## Shortening the build and launch cycle

Use [LaunchAPPL shared mode](https://github.com/autc04/Retro68#launchappl-and-the-test-suite) with a disposable development guest. Use a private, empty scratch folder for this guest alone. Quit the previous app and run LaunchAPPLServer from a writable folder with no valuable files named Retro68App or out. Choose Connection > Shared Files and select the scratch share. The pinned Docker image contains the host client. Our PPC server was built separately from [Retro68 source](https://github.com/autc04/Retro68/tree/195f854709fe44307f64953c79a9d30bebcdc0ac/LaunchAPPL). Keep this arrangement out of ordinary installations.

For a terminating test, run `python3 tools/ppc_probe.py` from the Apps
root to build and inspect a PowerPC MacBinary with the pinned compiler.
To also execute it with the waiting server, run
`python3 tools/ppc_probe.py --share /path/to/scratch`. Each invocation
builds a new random identifier into the [probe](../tests/Probe.c).
It decodes three mono samples with WaveDeck's decoder, appends the six
stereo values and identifier to the server's `out` file, then quits.
This adapts [Retro68's 68K test recipe](https://github.com/autc04/Retro68/blob/195f854709fe44307f64953c79a9d30bebcdc0ac/.agents/skills/retro68-launchapp-test-apps/SKILL.md)
to PowerPC.

The [runner](../tools/ppc_probe.py) prints the MacBinary path and fork
hashes. After a successful client exit, it saves stdout in `result.log`
beside `Probe.bin` under `build/probe-*`. Expect one matching result.
Check for stale, duplicate or incomplete output if verification fails.
This checks decoder execution only. Sound, UI and installed fork identity
need separate tests. The identifier detects stale results in a trusted
lab and provides no authentication.

After building with `make update-disc`, inspect a file or send it to the waiting guest.

```sh
python3 tools/warm.py build/update-trial/MonitorLive.bin
python3 tools/warm.py build/update-trial/MonitorLive.bin --share /path/to/scratch
```

Look for SheepMonitor 7 in front, pause it and try Refresh. Quit within 45 seconds. The client also has a 60-second outer timeout for an unresponsive server. If channel files remain after interruption, stop the server and use a fresh scratch share. A successful client exit alone cannot establish which build ran. For a returned MacBinary copy, check the creator and both fork digests. Finder flags and filenames can change.

```sh
python3 tools/warm.py build/update-trial/MonitorLive.bin --compare /path/to/Retro68App.bin
```

This comparison checks identity against local output. Use trusted inputs. Keep the offline media route for release checks.

## Repainting a live list

[SheepMonitor](../apps/SheepMonitor/Changes.h) compares visible slots after sorting. Narrow invalidation lets QuickDraw clip drawing during BeginUpdate. Updating the sample and footer still matters when no process changes. The largest partition sets every bar's scale, so even an offscreen process can force a full redraw. Keep ordinary exposure, sort and scrolling paths intact.

To compare pixels, pause, refresh once, capture the window, sort twice without resampling and capture it again. Keep the pointer outside. The client areas matched on Platinum and Onyx at 640 by 480. This checks rendering on those samples. It does not measure live CPU time.

Also open File during live sampling, hold for three seconds and release
outside the menu. Record sample numbers during the hold and after release.
Check for catch-up bursts, stray commands and lost input. Pause, sort twice,
and compare a stable crop before and after a menu covers it. Capture the
actual menu as evidence. A keyboard command alone bypasses tracking.
[AppleBridge's G4 notes](https://github.com/LoetLuemmel/AppleBridge/blob/9fbca540518ecb40ce79e927b3aff5af5ec9d22c/docs/OPERATING_NOTES.md#L2905-L2919)
describe Finder tracking delaying replies. When automating, schedule
release independently of a response from the guest.

## REALbasic as a second implementation

The 3.5.2 demo produced a standalone PPC folder counter. Run the same small folder through a stopped-disk inventory and the compiled app. Check child counts, data lengths and resource lengths independently. On the Players fixture the app found four files, one directory, 278,929 data bytes and 13,948 resource bytes. Across three fresh guest copies, all 16 repeated selections matched the stopped disk. Each mode accounted for six Integer and two Double checks. An earlier anomalous IDE reading did not recur. Its cause remains unknown. Use the demo for small comparisons only. Its compiled apps expire and the prototype uses bounded lists and integer totals.

## Phase C ForkScope comparison

Host edits used the same window-title change, the same private Finder icon
and the same running Mac OS 9.2.2 guest. The stopwatch included staging,
build, transfer of both forks, launch, title inspection and capture. The
three successful warm trials per path excluded app quit and IDE setup.

| Path | Median seconds | Range |
| --- | ---: | ---: |
| Retro68, cached CMake tree, new container per edit | 3.31 | 2.67 to 4.65 |
| CodeWarrior 8, open Debug project, 1.25 s bridge pause | 4.34 | 3.25 to 4.43 |
| CodeWarrior 8, same checks without the pause | 2.11 | 2.04 to 5.61 |

The launcher and observer took as much as 4.65 seconds on one trial.
One additional attempt stopped before compiling because the Control Strip
briefly had focus. Retry that state for a bounded time. Refuse an unexpected
project, target, editor, dialog or selection. The new IDE selection highlight
also required review before reusing a pixel check. Keep Retro68 as the
default for repeatable builds and CodeWarrior as an optional reference.
A fixed delay can be trialled at zero when every changed build is checked.

A deliberate preprocessor error left the previous executable intact on both
paths. Require a fresh marker in the data fork and in the captured window.
The unchanged CMake run returned identical forks. Explicit Compile and Make
on unchanged source in CodeWarrior produced a different data hash and the
same resource hash on one repeat. The cause was not isolated. The comparison
covers one application, two different build configurations and an emulator.

## Building an editable window

For Save a Copy, see [SheepEdit's name suggestion](../apps/SheepEdit/CopyName.h).
Budget 31 MacRoman bytes including the copy marker and final extension when it
fits. A suggestion cannot reserve a name. Let the File Manager check the
destination. Run `make test` for the [host cases](../tests/edit_navigation.c).

1. Draw `LabFieldFrame` around the text area before drawing the text.
   Leave room for the ring outside the frame. Pass logical focus. The
   helper also checks whether the window is frontmost. Keep artwork such
   as a waveform separate from the input surface.
2. For one short field follow [Scout](../apps/Scout/Scout.c). Call
   `EditBegin`, install `EditCommands(EditAvailable)` and route field
   commands through `EditCommand`. Read the field after key and menu
   edits. Only rebuild a filtered list when the text changes. Moving the
   caret or copying must preserve the selected row.
3. For two targets follow [SheepShell](../apps/SheepShell/Shell.c).
   Choose one owner for typing, the caret, the focus ring and Edit menu
   availability. Returning to input also clears the transcript selection
   and its status.
4. For a document link SheepKit. Use `LabAskSave` for interactive
   requests with modified work. Save still requires a successful write.
   Don't Save authorizes one replacement. Keep the old contents and
   modified state until the incoming document is valid. Guard nested
   events while a dialog is open. If a modal loop would starve a stream,
   let the user stop playback first as in [CueSheet](../apps/CueSheet/CueSheet.c).

[Check the result in two appearances](regression.md#focus-and-command-ownership).

## Utility windows beside a document

For a selection inspector or a live meter, give the view its own system
floating window. A single document still owns keyboard input and commands.
[SheepDisk](../apps/SheepDisk/Palette.h) follows the selection.
[SheepFetch](../apps/SheepFetch/Views.h) also tracks incoming bytes across
attempts, independently of selection. Closing a view never stops the work.

Use the opt-in LabKit build in [family.cmake](../family.cmake) with
`LAB_PALETTE`, the target's own LabKit.c and WindowsLib. Register once
from the first idle callback after the main window appears.

```c
static LabPalette info;
/* On first idle, compute fitsBesideQueue from the actual window widths. */
LabPaletteOpen(&info,"Transfer Info",'J',"SheepFetch Transfer Prefs",'ShF1',
               x,y,248,254,fitsBesideQueue,paintTransfer);
/* When the selection or transfer state changes. */
LabPaletteRefresh(&info);
```

- Give each view static storage, a distinct shortcut and a distinct preference
  filename of at most 31 bytes. Pick a short, fixed title. The Window menu
  owns Show and Hide. Check for a zero return if a view is essential.
- Read a snapshot in the paint callback. Never start I/O on exposure.
  Invalidate on a change and bound redraws during long transfers. Record
  throughput using elapsed ticks. A full bar describes bytes processed.
  Only successful validation and publication justify a Saved label.
- Place the main inspector beside the document when possible. Offer secondary
  meters on demand. Allow overlap on smaller screens and leave commands clear.
  Test a fresh launch, each close box, keyboard commands, Finder round trips
  and restoring a saved layout after a change of resolution.

[The helper](../kit/SheepKit/Palettes.inc) supports up to four utility
views on the primary screen. It restores visibility independently of position.
It does not manage editable controls, live screen changes or multiple documents.

For a changing list, track selection by a stable identifier. In
[SheepMonitor](../apps/SheepMonitor/Inspect.h) the two halves of the process
serial number distinguish applications even when their names match. Sorting
can move the selected row. A partial enumeration can temporarily omit it.
Clear stale values immediately and wait for a complete sample before dropping
the identity. Use the [mouse and keyboard checks](regression.md#monitorlive-selection-and-floating-windows)
after any change to window ordering or activation.

For a clickable list, set the optional palette click callback before the
first open. [WaveDeck](../apps/WaveDeck/Views.h) uses palette-local coordinates
and keeps command ownership in the player. A click on a title selects a
track. A click in an empty row does nothing. Keep an equivalent path through
the main window when the playlist is hidden. Meter updates should read the
same playback state without changing the transport.
