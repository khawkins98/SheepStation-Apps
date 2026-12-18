# Native application family

The [family targets](../family.cmake) share a single copy of SheepKit. Most use the ordinary LabKit event loop. SheepEdit uses the same document hooks as CueSheet. These are PowerPC classic Toolbox builds. Use a disposable writable copy of the complete folder for write tests, and close applications before replacing their files. Open only trusted packages, lists and scripts.

## Shared design

[Family.h](../kit/SheepKit/Family.h) adds an optional heading, dividers, keyed legend and status strip to LabKit. Thirteen managed applications use the shared heading. PressView uses ClassicUI. See the [whole-family review](family-review.md) for the application scorecard and the distinction between managed and standalone builds.

- Use the application's own 32-pixel Finder icon, a Geneva title and a smaller task or mode label. Bound both lines by the first native button. Keep menus, input, scroll bars and buttons native.
- Resolve the window background and chrome text through Appearance at paint time. Use paired colors inside instruments. Mint marks commands and the left channel, honey marks guidance and the right channel. Disk blue and sage repeat in the legend and fork meter. Use text or position alongside color.
- Keep playback and scan redraws relative to the live content rectangle. A compact window needs its own invalidation coordinates. Test both a 640 by 480 desktop and a larger one with Platinum and Onyx before adopting a layout more broadly.
- The terminal starts with a few examples. Help lists the full command set. Disk map percentages refer to the current folder and fork filter, rounded separately. Small tiles omit details. Select one to read its fork sizes below. WaveDeck uses a time ruler and a TickCount estimate of playback position. Space plays or stops. The ruler does not seek.

The 16 December 2026 trial used disposable Mac OS 9.2.2 guests with ROM v02.28. Platinum at 1024 by 768 and Onyx at 640 by 480 exercised the console, the measured-tree handoff and playback display. The Onyx reminder obscured some lower controls. The final narrow-tile adjustment ran on Platinum. Audio used the dummy driver. Audibility and real PowerPC timing remain unmeasured.

SheepShell lets you copy selected output rows. Cut and Clear apply only to
selected input. Paste returns to the prompt. Press Return to run a command.

## Working with files

SheepCommander has a separate scroll bar for each folder. Click a heading, press Tab or use the left and right arrows to change the source side. The footer names the destination. Copy requires a file, different folders, a complete destination listing and no visible exact match. The subtitle shows the direction of a copy. Sizes match only when the exact name and the lengths of both forks match. Use Verify for a byte comparison. A partial opposite listing shows a question mark for unobserved names.

In SheepEdit use Edit for Undo, clipboard commands, Clear and search. Clear removes the selection without copying it. Undo applies to the document and is disabled while typing in Find or Line. Press Escape to return to the document.

The SheepEdit window title names the open document. New, Open, Close and
Quit ask about unsaved edits. Save opens Save a Copy. Choose a new name.
Cancel returns to the editor. If you choose Don't Save and then cancel
Open, the edits are still there. Closing the only window exits SheepEdit.
Both editors refuse a Quit Apple event while edits are unsaved. In
CueSheet stop playback with Escape before closing a modified list. Save
writes a new copy. Cancel keeps the current list and its edits.

In SheepEdit, drag one Finder file of type `TEXT` onto the white source pane. Look for an outline before releasing. This opens the file in place of the current document. The Find and Line field, gutter and controls are outside the target. Save a Copy first if the document is modified. File > Discard Changes restores the last saved text after confirmation. Close any Open or Save dialog before dragging.

The outline checks file information. On release, SheepEdit checks the contents for plain MacRoman text within 24 KiB and 900 lines. A failed read leaves the current document intact. Folders, aliases and groups of files are unsupported. Use Command-O for untyped text or when window drops are unavailable.

SheepEdit highlights the current source line. A wrapped continuation has no number. Command-L follows the same carriage-return boundaries as the gutter. Command-F searches for an exact, case-sensitive match. Command-G finds the next match and Command-B finds the previous one. The status bar shows the direction and tells you when the search wraps. Save a Copy creates a new file without replacing an existing one.

Scout uses TextEdit for the name and system selection colors. Command-1 through Command-4 choose All Files, Documents, Applications and Resources. Command-F selects the query. Escape clears it. Choose a channel, type a filename fragment, then use Command-S to export the matches or Command-E to show the selected file. The inspector reports both fork sizes. Finder selection verification requests the alias with the selection, checks a single returned file and compares its volume, parent and name. The older two-event lookup failed for a folder copied to the desktop on the Platinum guest.

On 16 December 2026 the second group ran in isolated Mac OS 9.2.2 guests with ROM v02.28. A compact Onyx trial exercised a same-size mismatch, verified copying, duplicate refusal, independent scrolling, search, a line jump and saving three lines. Platinum exercised an application-channel export. Independent disk reads checked the copy and saved content. The final Platinum build also showed a wrapped comment followed by the correct third line and verified Finder selection from the desktop. Onyx repeated Finder selection from the managed Scout installation. The registration reminder still overlaps lower controls. Physical Macs remain unmeasured.

## First use

| App | First task | Boundary |
|---|---|---|
| SheepShell | Try `help`, `ls` and `df -h`. Drop a folder to measure [recursive disk usage](disk-usage.md). Command-D reveals the largest file. Enter `map` for SheepDisk. Try [`station`](native-station.md) for optional image details. | Local File Manager commands. No host command interpreter. |
| SheepDisk | Press Command-O to select a folder or Command-L to open a [saved snapshot](investigations.md). Press Command-F to cycle forks, Return to descend and Command-E to reveal. Command-I queries [Station Disk Info](native-station.md). Command-H sends the current rows when authorized. | Logical byte counts. Interrupted scans stay visibly partial. |
| SheepMonitor | Command-P pauses, Command-R refreshes, Command-T changes order, Command-S exports. | Up to 128 processes. Active ticks are cumulative. |
| SheepCommander | Choose Left and Right, select a single file, press Command-K to copy and Command-V to compare. | Existing names are refused. Compare both forks. |
| SheepArchive | Choose Source and Target. Command-P creates a .shp beside the selected file. Command-V checks it and Command-R restores it. | One uncompressed file with Finder metadata and both forks. |
| SheepEdit | Open a script, search or jump to a line, and save a new copy. | Plain MacRoman text up to 24 KiB. Compile separately. |
| Scout | Command-O picks a folder. Type a substring, choose a channel, Command-E reveals and Command-S exports. | First 256 entries in one folder with ASCII case folding. |
| WaveDeck | Command-G generates a test tone. Space toggles playback. Command-O opens a PCM WAV. | Up to 3 MiB and 524,288 frames. |
| PressCheck | Choose a folder. Escape pauses, Space resumes, Command-R compares with the first complete scan and Command-S exports a tab-separated manifest. | In-memory baseline, 4,096 entries and 32 directory frames. Command-B replaces the baseline. |
| ScriptDeck | Command-O chooses a compiled AppleScript. Command-R runs and Command-S exports its result. | Guest permissions. Command-period cancellation requires cooperative callbacks. |
| SheepFetch | Open a trusted list, choose Save in, press Command-R to download and Command-V to verify. | Web transfers require networking and URL Access. Local verification and Depot imports work offline. |
| CueSheet | Command-G plays and arms the next cue. Command-E edits its note. | Keep linked WAV files in place. |
| PressView | Command-O opens a PressCheck report. Compare favorites in Details. | 4,096 rows and 1,000,000 bytes. |
| SheepPkg (manual mode) | Choose a package Catalog and a new empty Target. Select a row, Verify and Install. Click Roll Back to undo an upgrade. Command-B is available only in standalone SheepPkg. | Unsigned local packages. Use a separate target away from installed apps and their sources. |
| TimeCapsule | Keep Vault next to TimeCapsule. Press 1 then I to install, 2 then S to stage, relaunch and press R to finish. Press 1 then I to restore the earlier version. | Only the two accompanying SheepMonitor packages. Each commit creates a new entry. |

## Companion files

### Phase C recovery tools

* [SheepCommander 3](commander-compare.md) distinguishes matching fork sizes from verified content and identifies which fork differs. Refresh clears the results.
* [SheepArchive 4](archive-recovery.md) asks for a restore folder before the first extraction. Choose a folder outside Installed.
* [CueSheet 3](cue-recovery.md) checks links on open. Command-R looks for missing clips in a selected folder. Command-K checks the repaired list before you save a copy.
* [SheepFetch 6](depot.md#try-it-safely) checks a custom folder again before a transfer. If it moved or went offline, reconnect the volume and choose Save in. Verify can still read a locked volume.

**Before upgrading or rolling back**, save working files outside Installed. The manager rotates entire application folders. Older generated scripts, downloads and restored files saved there can move into Previous or Retained folders. See [the ScriptDeck trial](family-review.md#release-priorities).

**ScriptDeck 3.** New scripts go in Documents:ScriptDeck on the system disk. The first creation request makes the folder. Command-O reopens existing scripts. If a file blocks folder creation, choose another name for the blocking file in Finder. Older examples stay where they were, including in Previous or Retained folders. Command-I creates [Investigation.scpt](investigations.md) for SheepDisk. Command-T creates [TreeReport.scpt](disk-usage.md) for a recursive scan. Finder opens newly created scripts in ScriptDeck for review. Choose Run separately. Command-E writes seven small example scripts in Documents:ScriptDeck. Command-F builds a separate FolderReport script. Run SheepShell first so AppleScript can find it by name. When run, FolderReport asks for a folder and reports the child count, known data bytes, known resource bytes and number of unknown sizes. The report handles up to 256 direct children. The script uses guest Apple Events. Regenerate the SheepShell dictionary with `python3 apps/SheepShell/dictionary.py` when its vocabulary changes.

**SheepFetch.** Each row of Fetch List contains a leaf name, byte count, SHA-256 hex digest and complete URL separated by tabs. Use a trusted source independent of the download. The limit is 32 rows, 16 KiB for the list and 16 MiB per file. Use Documents:SheepFetch:Downloads or choose a destination with Save in. See the [inbox guide](depot.md#try-it-safely). Avoid assuming support for contemporary HTTPS. Fetch verifies whole-file digests. SheepPkg verifies the payload against its internal trailer.

**TimeCapsule.** [The package generator](../apps/TimeCapsule/vault.py) builds Vault/Monitor 1.shp and Vault/Monitor 2.shp from SheepMonitor and its alternate build, then compiles their expected SHA-256 values into TimeCapsule. The package header uses a fixed date of January 1, 2000 to avoid making the install history depend on compiler wall time. Finder bundle flags accompany the icons. Keep the two package files and TimeCapsule from the same build. Start with a new Vault when changing the pinned payloads. Earlier journal entries are retained inside their original Vault. A malformed record or incomplete draft can block writes. Recovery covers verified Draft and Ready directories, without a power-loss guarantee.

To test SheepPkg independently, select a copy of Vault as the catalog and a different empty folder as the installation target. The two versions share a creator code and name. Quit every running SheepMonitor before changing versions. Keep the alternate MonitorUpdate binary out of user-facing app lists.

## Validation

Build results and packaging checks alone do not demonstrate guest usability. For each new candidate, record the exact revision and tools, run its workflow on disposable files, check both forks where applicable, and capture guest evidence outside source control. The original host-specific paths in PressCheck and ScriptDeck have been removed. Include the interactive chooser, script compilation and script execution in subsequent guest tests.

## Managed utilities

The update disc offers SheepMonitor 6, SheepArchive 6 and SheepFetch 8. All three support 640 by 480. The Kaleidoscope registration reminder can obscure lower status lines. Use a larger desktop for more room.

* **SheepMonitor** scales partition bars against the largest sampled process. Press Command-T to sort, Space to pause, Command-R to take a single step and Command-S to save a text report. Reported free memory can exceed the partition value. Active ticks accumulate over time. The ordinary suite still includes the practice build of SheepMonitor. Use MonitorLive.bin for the dashboard. Vault uses practice versions 1 and 2. TimeCapsule 5 accepts the current practice packages and the verified pair from `a21642a`. Preserve Installed:Vault during an upgrade, including its journal and any pending recovery.
* **SheepArchive** initially measures the selected file on disk. After Pack, Verify or Restore succeeds, the meter shows the two logical fork sizes inside the archive. Selecting another item clears that result. Try packing a test application in Inbox and restoring to an empty Restored folder. A duplicate restore leaves the existing copy intact.
* **SheepFetch** displays the expected and received SHA-256 values together. The green result means the length and digest match. Check the separate operation status for save errors. Command-H reads a trusted Sheep Depot disc, Command-R imports the selected package and Command-V checks the local copy. Verify the source separately before using a list.

## Rehearsal and recovery

These three version 2 releases use native controls and fit a 640 by 480 desktop. The Kaleidoscope registration reminder can cover lower controls. Try the shortcuts below or use a larger desktop.

* **CueSheet** expects Cues one level above the application folder. Command-G starts playback and arms the following cue unless Hold is enabled. The dark panel follows the live clip. The selected row and notes follow the armed cue. Escape stops playback. Command-E edits the note, Return ends editing, Command-U moves the cue up and Command-S saves a linked copy. Keep the WAV files available.
* **ScriptDeck** creates Rehearsal.scpt in Documents:ScriptDeck with Command-N. It selects the new file without running it. Command-R computes a 24-cue schedule in 30-second steps. Previous and Next browse the retained text without rerunning the script. Command-S exports the result and diagnostics. The display prefers field or word breaks and splits long tokens. Export preserves the retained text without display breaks, up to 1023 bytes. Command-M toggles a simulated component failure. Only run scripts you trust.
* **TimeCapsule** uses its own Vault. Try 1 then I, 2 then S, quit and relaunch, then R to finish the interrupted installation. Alternate 1 and 2 with I to create six entries. Older and Newer move five entries at a time through the 64-entry journal. Browsing leaves the current installation and selected release unchanged. Refresh returns to the newest page. Only the two original practice packages are accepted.

## Print handoff

**PressCheck 2** scans logical fork lengths and hashes from a local folder. Command-O chooses the job. Escape pauses and Space resumes. The first complete scan becomes a baseline. Change a file and use Command-R, then Command-J to cycle through changed rows or risky aliases. The footer shows the selected path and prefixes of the data and resource SHA-256 values in that order. Command-S exports both full digests. Removed entries appear only in the report. Command-B accepts the current scan as the new in-memory baseline.

**PressView 2** reads that report. Command-O now opens it. Command-[ and Command-] page backward and forward in groups of 32. The compact window keeps both fork columns. Mark favorites in Browse, compare them in Favorites and use Details to distinguish matching names by location. Opening another valid report resets session favorites. Command-T toggles between native and ClassicUI buttons for comparison.

Keep the SDK License with the optional viewer. It accepts a Classic Mac CR-terminated export up to 1,000,000 bytes and 4,096 rows including removals. A large valid PressCheck export can exceed those limits. Header, column, size and digest format checks do not authenticate a report or reread source files. These tools inspect files and their changes. They do not interpret page layouts, fonts or embedded images.
