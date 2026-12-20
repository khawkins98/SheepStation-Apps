# Native application family

The [family targets](../family.cmake) share a single copy of SheepKit. Most use the ordinary LabKit event loop. SheepEdit uses the same document hooks as CueSheet. These are PowerPC classic Toolbox builds. Use a disposable writable copy of the complete folder for write tests, and close applications before replacing their files. Open only trusted packages, lists and scripts.

The separate [SheepOverview experiment](sheep-overview.md) switches applications and cooperating documents. It is a private build outside the managed suite.

## Shared design

Use the [SheepStation design system](application-design.md) for layout, appearance and window behavior. [Family.h](../kit/SheepKit/Family.h) supplies headings, dividers, a keyed legend and a status strip for LabKit applications. PressView uses ClassicUI.

- The terminal starts with a few examples. Help lists the full command set. Disk map percentages refer to the current folder and fork filter, rounded separately. Small tiles omit details. Select one to read its fork sizes below.

The 16 December 2026 trial used disposable Mac OS 9.2.2 guests with ROM v02.28. Platinum at 1024 by 768 and Onyx at 640 by 480 exercised the console, the measured-tree handoff and playback display. The Onyx reminder obscured some lower controls. The final narrow-tile adjustment ran on Platinum. Audio used the dummy driver. Audibility and real PowerPC timing remain unmeasured.

### SheepShell worksheet

- **Commands** (Command-/) opens beside the worksheet when space allows.
  Choose Folder, Disk, Files or Shell. Click an example to put the command
  in the input field. Edit it, then press Return or click Run. For example,
  choose Files, click `cat`, type the start of a text filename and press
  Tab to complete it. Down brings back the draft before execution.
- **History** (Command-H) shows up to 24 commands from this session,
  newest first. Older and Newer move six entries at a time. Click to
  recall the full command, including arguments that do not fit the row.
  The Window menu toggles either palette. Their positions and visibility
  are preferences. The command list disappears at quit.
- **List Forks**, **Volumes** and **Usage** run immediately and leave
  the current draft in place. Escape stops a running scan. Clear Display
  clears the transcript and leaves history available. Close the Command
  Guide or History Sheet before clearing the display.
- Use File > Command Guide or History Sheet for a searchable reference
  inside the worksheet. Escape returns to output. Typing `history` prints
  the list into the transcript. Save Log includes the transcript even
  when a reference is visible.
- Command-T selects an output row. Option-arrows move and Shift-arrows
  extend. Command-L recalls a selected command. Cut and Clear apply only
  to input. Paste returns to the prompt. Command-E saves selected rows.
  Command-J toggles dark paper for this session.

## Working with files

SheepCommander has a separate scroll bar for each folder. Click a heading, press Tab or use the left and right arrows to change the source side. The destination pane names its folder. Command-J toggles the [Comparison palette](commander-compare.md). Copy requires a file, different folders, a complete destination listing and no visible exact match. The subtitle shows the direction of a copy. Sizes match only when the exact name and the lengths of both forks match. Use Verify for a byte comparison. A partial opposite listing shows a question mark for unobserved names.

In SheepEdit use Edit for Undo, clipboard commands, Clear and search. Clear removes the selection without copying it. Undo applies to the document and is disabled while typing in Find or Line. Press Escape to return to the document.

The SheepEdit window title names the open document. New, Open, Close and
Quit ask about unsaved edits. Save opens Save a Copy. Choose a new name.
Cancel returns to the editor. If you choose Don't Save and then cancel
Open, the edits are still there. Closing the only window exits SheepEdit.
Both editors refuse a Quit Apple event while edits are unsaved. In
CueSheet stop playback with Escape before closing a modified list. Save
writes a new copy. Cancel keeps the current list and its edits.

In SheepEdit, drag one Finder file of type `TEXT` onto the white source pane. Look for an outline before releasing. This opens the file in place of the current document. The Find & Line palette, gutter and controls are outside the target. Save a Copy first if the document is modified. File > Discard Changes restores the last saved text after confirmation. Close any Open or Save dialog before dragging.

The outline checks file information. On release, SheepEdit checks the contents for plain MacRoman text within 24 KiB and 900 lines. A failed read leaves the current document intact. Folders, aliases and groups of files are unsupported. Use Command-O for untyped text or when window drops are unavailable.

SheepEdit highlights the current source line. A wrapped continuation has no number. Command-L follows the same carriage-return boundaries as the gutter. Command-F searches for an exact, case-sensitive match. Command-G finds the next match and Command-B finds the previous one. The status bar shows the direction and tells you when the search wraps. Save a Copy creates a new file without replacing an existing one.

Scout searches up to 256 catalog entries in the current folder. Click
**Desktop** (Command-D) to search the startup disk's Desktop folder. This
keeps the name, channel and fork filters. Finder can show desktop items
from several disks together. Scout searches one folder at a time.
**Folder...** (Command-O) chooses another location.

Command-1
through Command-4 choose All Files, Documents, Applications or Resources.
Command-F selects the name field and Escape clears the text. Command-B
requires both forks to contain data. Use the arrow keys to select a result
and Command-E to show it in Finder.

- **Preview** (Command-P) follows the selection. Scout samples at most
  512 bytes from plain TEXT files while the palette is open. It skips
  aliases and hides samples with nonprinting bytes. Use Rescan after edits.
- **Save Search** (Command-K) keeps up to four sets of criteria in the
  system Preferences folder. Show Saved Searches with Command-J. Click a
  saved row to apply its name, channel and fork setting to the current
  folder and rescan. To free a slot, apply it and choose File > Remove
  Current Search. This leaves the matching files alone.
- **Export** (Command-S) writes a text report of the current matches.
  This is a snapshot. To run the search again, use the saved criteria.

Finder selection verification requests the alias with the selection, checks a single returned file and compares its volume, parent and name. The older two-event lookup failed for a folder copied to the desktop on the Platinum guest.

On 16 December 2026 the second group ran in isolated Mac OS 9.2.2 guests with ROM v02.28. A compact Onyx trial exercised a same-size mismatch, verified copying, duplicate refusal, independent scrolling, search, a line jump and saving three lines. Platinum exercised an application-channel export. Independent disk reads checked the copy and saved content. The final Platinum build also showed a wrapped comment followed by the correct third line and verified Finder selection from the desktop. Onyx repeated Finder selection from the managed Scout installation. The registration reminder still overlaps lower controls. Physical Macs remain unmeasured.

## First use

| App | First task | Boundary |
|---|---|---|
| SheepShell | Try `help`, `ls` and `df -h`. Drop a folder to measure [recursive disk usage](disk-usage.md). Command-D reveals the largest file. Enter `map` for SheepDisk. Try [`station`](native-station.md) for optional image details. | Local File Manager commands. No host command interpreter. |
| SheepDisk | Press Command-O to select a folder or Command-L to open a [saved snapshot](investigations.md). Press Command-F to cycle forks, Return to descend and Command-E to reveal. Command-I queries [Station Disk Info](native-station.md). Command-H sends the current rows when authorized. | Logical byte counts. Interrupted scans stay visibly partial. |
| SheepMonitor | In MonitorLive, click a row or use the arrow keys. Command-J toggles Memory and Command-H toggles Activity History. Command-P pauses, Command-R refreshes, Command-T changes order, Command-S exports. | Up to 128 processes. Active ticks are cumulative. |
| SheepCommander | Choose Left and Right, select a single file, press Command-K to copy and Command-V to compare. | Existing names are refused. Compare both forks. |
| SheepArchive | Choose Source and Target. Command-P creates a .shp beside the selected file. Command-V checks it and Command-R restores it. | One uncompressed file with Finder metadata and both forks. |
| SheepEdit | Open a script, search or jump to a line, and save a new copy. | Plain MacRoman text up to 24 KiB. Compile separately. |
| Scout | Command-O picks a folder. Type a substring, choose a channel, Command-E reveals and Command-S exports. | First 256 entries in one folder with ASCII case folding. |
| WaveDeck | Command-O adds a WAV. Space plays, resumes or stops. Command-H pauses. Command-J toggles Playlist and Command-M toggles Stereo Levels. | One generated track plus seven session files. Each PCM WAV can contain up to 524,288 frames and occupy up to 3 MiB. |
| PressCheck | Choose a folder. Escape pauses, Space resumes, Command-R compares with the first complete scan and Command-S exports a tab-separated manifest. | In-memory baseline, 4,096 entries and 32 directory frames. Command-B replaces the baseline. |
| ScriptDeck | Command-O chooses a compiled AppleScript. Command-R runs the selected script. Command-S exports the viewed run. Command-D reads an application dictionary. | Guest permissions. Command-period cancellation requires cooperative callbacks. |
| SheepFetch | Open a trusted list, choose Save in, press Command-R to download and Command-V to verify. | Web transfers require networking and URL Access. Local verification and Depot imports work offline. |
| CueSheet | Command-G plays and arms the next cue. Command-E edits its note. | Keep linked WAV files in place. |
| PressView | Command-O opens a PressCheck report. Compare favorites in Details. | 4,096 rows and 1,000,000 bytes. |
| SheepPkg (manual mode) | Choose a package Catalog and a new empty Target. Select a row, Verify and Install. Click Roll Back to undo an upgrade. Command-B is available only in standalone SheepPkg. | Unsigned local packages. Use a separate target away from installed apps and their sources. |
| TimeCapsule | Keep Vault next to TimeCapsule. Press 1 then I to install, 2 then S to stage, relaunch and press R to finish. Select the earlier entry, Preview, then Restore to append a matching copy. | Only the two accompanying SheepMonitor packages. Each commit creates a new entry. |

## Companion files

### Phase C recovery tools

* [SheepCommander 3](commander-compare.md) distinguishes matching fork sizes from verified content and identifies which fork differs. Refresh clears the results.
* [SheepArchive 4](archive-recovery.md) asks for a restore folder before the first extraction. Choose a folder outside Installed.
* [CueSheet 3](cue-recovery.md) checks links on open. Command-R looks for missing clips in a selected folder. Command-K checks the repaired list before you save a copy.
* [SheepFetch 6](depot.md#try-it-safely) checks a custom folder again before a transfer. If it moved or went offline, reconnect the volume and choose Save in. Verify can still read a locked volume.

**Before upgrading or rolling back**, save working files outside Installed. The manager rotates entire application folders. Older generated scripts, downloads and restored files saved there can move into Previous or Retained folders. See [the ScriptDeck trial](family-review.md#release-priorities).

**ScriptDeck workspace.** Keep up to 16 compiled scripts in the session. Up and Down change the Run target and return to the review screen. Left and Right browse the last five reports without changing that target. The chooser refuses plain TEXT files without a resource fork, including exported reports. Other selected files can still fail when loaded. Check the source before running. Check the script name above the output and the run number in the output before acting. Copy Result (Command-C) copies all retained pages together. Save Result includes diagnostics even on failure. Save important results before quitting.

Read Dictionary (Command-D) opens a trusted application's resource fork. Command-J shows or hides the floating dictionary. More cycles through groups of commands. Select a row to inspect its argument and return type. Copy Name copies just the verb. Reading terms never sends the displayed events. The reader supports the family’s static English v1 single-suite command table in resource `aete` 0, up to 32 KiB and 32 verbs without named parameters. It does not interpret class tables or request dynamic terminology. An unsupported dictionary clears the previous verbs.

**ScriptDeck examples.** New scripts go in Documents:ScriptDeck on the system disk. The first creation request makes the folder. Command-O reopens existing scripts. If a file blocks folder creation, choose another name for the blocking file in Finder. Older examples stay where they were, including in Previous or Retained folders. Command-I creates [Investigation.scpt](investigations.md) for SheepDisk. Command-T creates [TreeReport.scpt](disk-usage.md) for a recursive scan. Finder opens newly created scripts in ScriptDeck for review. Choose Run separately. Command-E writes seven small example scripts in Documents:ScriptDeck. Command-F builds a separate FolderReport script. Run SheepShell first so AppleScript can find it by name. When run, FolderReport asks for a folder and reports the child count, known data bytes, known resource bytes and number of unknown sizes. The report handles up to 256 direct children. The script uses guest Apple Events. Regenerate the SheepShell dictionary with `python3 apps/SheepShell/dictionary.py` when its vocabulary changes.

**SheepFetch.** Each row of Fetch List contains a leaf name, byte count, SHA-256 hex digest and complete URL separated by tabs. Use a trusted source independent of the download. The limit is 32 rows, 16 KiB for the list and 16 MiB per file. Use Documents:SheepFetch:Downloads or choose a destination with Save in. See the [inbox guide](depot.md#try-it-safely). Avoid assuming support for contemporary HTTPS. Fetch verifies whole-file digests. SheepPkg verifies the payload against its internal trailer.

**TimeCapsule.** [The package generator](../apps/TimeCapsule/vault.py) builds Vault/Monitor 1.shp and Vault/Monitor 2.shp from SheepMonitor and its alternate build, then compiles their expected SHA-256 values into TimeCapsule. The package header uses a fixed date of January 1, 2000 to avoid making the install history depend on compiler wall time. Finder bundle flags accompany the icons. Keep the two package files and TimeCapsule from the same build. Start with a new Vault when changing the pinned payloads. Earlier journal entries are retained inside their original Vault. A malformed record or incomplete draft can block writes. Recovery covers verified Draft and Ready directories, without a power-loss guarantee.

To test SheepPkg independently, select a copy of Vault as the catalog and a different empty folder as the installation target. The two versions share a creator code and name. Quit every running SheepMonitor before changing versions. Keep the alternate MonitorUpdate binary out of user-facing app lists.

## Validation

Build results and packaging checks alone do not demonstrate guest usability. For each new candidate, record the exact revision and tools, run its workflow on disposable files, check both forks where applicable, and capture guest evidence outside source control. The original host-specific paths in PressCheck and ScriptDeck have been removed. Include the interactive chooser, script compilation and script execution in subsequent guest tests.

## Managed utilities

The update disc offers SheepMonitor 7, SheepArchive 7 and SheepFetch 9. All three support 640 by 480. The Kaleidoscope registration reminder can obscure lower status lines. Use a larger desktop for more room.

* **SheepMonitor** scales partition bars against the largest sampled process. Press Command-T to sort, Space to pause, Command-R to take a single step and Command-S to save a text report. Reported free memory can exceed the partition value. Active ticks accumulate over time. The ordinary suite still includes the practice build of SheepMonitor. Use MonitorLive.bin for the dashboard. Vault uses practice versions 1 and 2. TimeCapsule 5 accepts the current practice packages and the verified pair from `a21642a`. Preserve Installed:Vault during an upgrade, including its journal and any pending recovery.
* **SheepArchive** keeps the folder's fork lengths visible in the list. Command-J toggles [File Information](archive-recovery.md). After Pack, Verify or Restore succeeds, the inspector shows the enclosed file. Try packing a test application in Inbox and restoring to an empty Restored folder. A duplicate restore leaves the existing copy intact.
* **SheepFetch** displays the expected and received SHA-256 values together. The green result means the length and digest match. Check the separate operation status for save errors. Command-H reads a trusted Sheep Depot disc, Command-R imports the selected package and Command-V checks the local copy. Verify the source separately before using a list.

## Rehearsal and recovery

These three version 2 releases use native controls and fit a 640 by 480 desktop. The Kaleidoscope registration reminder can cover lower controls. Try the shortcuts below or use a larger desktop.

* **CueSheet** expects Cues one level above the application folder. Command-G starts playback and arms the following cue unless Hold is enabled. The left display and note editor follow the armed cue. The right display follows playback. Command-M toggles Stage Monitor, which shows the live note and estimated time remaining during playback. When stopped it previews the armed note. Command-Y arms the live cue without restarting it. Escape stops playback. Command-E edits the note, Return ends editing, Command-U moves the cue up and Command-S saves a linked copy. Keep the WAV files available. The startup check reports missing audio while leaving the first rehearsal cue armed. Command-K selects the first missing cue.
* **ScriptDeck** creates Rehearsal.scpt in Documents:ScriptDeck with Command-N. It selects the new file without running it. Command-R computes a 24-cue schedule in 30-second steps. Previous and Next browse the retained text without rerunning the script. Command-S exports the result and diagnostics. The display prefers field or word breaks and splits long tokens. Export preserves the retained text without display breaks, up to 1023 bytes. Command-M toggles a simulated component failure. Only run scripts you trust.
* **TimeCapsule** uses its own Vault. Try 1 then I, 2 then S, quit and relaunch, then R to finish the interrupted installation. Alternate 1 and 2 with I to create six entries. Older and Newer move five entries at a time through the 64-entry journal. Browsing leaves the current installation and selected release unchanged. Refresh returns to the newest page. Only pinned builds of the two practice releases are accepted. See [Preview a restore](#preview-a-restore).

## Print handoff

**PressCheck 5** scans logical fork lengths and hashes from a local folder. Command-O chooses the job. Escape pauses and Space resumes. The first complete scan becomes a baseline. Change a file and use Command-R, then Command-J to cycle through changed rows or risky aliases. The footer shows the selected path and prefixes of the data and resource SHA-256 values in that order. Command-S exports both full digests. Removed entries follow the current rows, with blank live sizes. File Info (Command-M) compares baseline and current byte counts and hash prefixes. A Changed label uses the full digest. Removed entries export baseline values and never contribute to current totals. Paths match exactly, so renaming a folder, even changing capitalization, can produce additions and removals throughout the subtree. Command-B accepts the current scan as the new in-memory baseline.

**PressView 3** reads that report. Command-O opens it. Command-J cycles through the whole report in Details, including changes outside the current page or Favorites. Both apps flag external and unresolved aliases and alias chains even if their bytes match. A removal takes priority over an old alias warning. Command-[ and Command-] page backward and forward in groups of 32. Each page remembers its selection and scroll position during the session. Favorites is one list with no paging. The compact window keeps both fork columns. Mark favorites in Browse, compare them in Favorites and use Details to distinguish matching names by location. Favorites show relative paths. The title names the active report. Opening a valid report resets page positions and session favorites. Invalid reports, including repeated identical paths, leave the current report and favorites intact. Command-T toggles between native and ClassicUI buttons for comparison.

Keep the SDK License with the optional viewer. It accepts a Classic Mac CR-terminated export up to 1,000,000 bytes and 4,096 rows including removals. PressCheck warns after saving a report beyond those limits. Header, column, size and digest format checks do not authenticate a report or reread source files. These tools inspect files and their changes. They do not interpret page layouts, fonts or embedded images.


### WaveDeck listening controls

Click the waveform to cue from that point to the end or drag across either
channel to select a range. Command-A restores the whole clip. Stop returns
to the start of the range. Pause and Resume use a guest-tick estimate of
position. The bars measure peaks in the decoded source samples. They cannot
detect an interruption in the sound output.

Click a title, use the arrow keys or choose Previous and Next. Changing
tracks while playing starts the new track. While stopped it cues the track.
Play next track advances only after playing the full clip. A selection ends
at its Out point. Allow a gap between tracks.

The playlist starts with Counterpoint. Keep WAV files in place as WaveDeck
rereads them when switching tracks. Command-D removes the current file from
the list and returns to Counterpoint. If a track fails to load, Command-D
removes the failed row and keeps the loaded audio. Files stay on disk. The playlist
lasts until quit. Window positions and visibility are saved separately.


### SheepEdit source navigation

- Click a gutter number to select a source line. A small continuation mark
  belongs to the same line. Command-J scrolls back to the selection.
- Command-F opens Find & Line for an exact, case-sensitive search. Press
  Return for the next match or click a result to select the first match
  on a particular line. The four-row preview counts a line only once.
  Command-E uses the selected text as a query, up to 44 MacRoman bytes.
  Command-G and Command-B visit individual matches in either direction.
- Command-L opens the same field for a line number. The Previous button
  is disabled in this mode. Command-G or Command-B recalls the last search.
  Escape or closing the palette returns typing to the source.
- Previous and Next in the Handlers row jump between lines beginning
  with `on` or `to`, wrapping at either end. Leading spaces and tabs are
  ignored. This is a text shortcut. It can match a declaration inside a
  block comment or a multiline string.
- Click AppleScript to browse six built-in examples. Click a title to
  preview it. Insert puts editable text below the selected line, using
  the current line if it is empty. Command-Z restores the prior selection.
  SheepEdit neither runs the examples nor loads installed dictionaries.


## Preview a restore

In TimeCapsule, click a journal row or press Left for an older entry and
Right for a newer one. The current installation stays at the top of
the journal. Command-M toggles Entry Info. On compact displays the
inspector can cover the release list. Hide it to see the install preview.
Show Current always targets the latest verified copy.

The inspector reads its sizes and digest prefix from a receipt. Preview
(Command-P) rechecks both saved forks and requires a matching local
package. Two releases can have identical byte counts. Even a trusted
package of the same version can belong to a different build.

During preview the highlighted source is the one Restore will use.
Escape returns to the previous install selection. Restore (Command-Y)
checks the source and journal again, extracts the matching package
and adds a new entry. Earlier copies remain in place. If the matching
package is missing, restore the original package in Vault and preview
again. Install uses the chosen release directly and does not promise
a match to an earlier entry.

Finish any staged recovery before previewing. At 64 entries, preserve
the entire Vault and start a fresh copy with its matching packages.
