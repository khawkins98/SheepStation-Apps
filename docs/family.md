# Native application family

Use this guide once you have [installed the apps](../README.md) on a
writable Mac OS 9 test disk. Try a disposable copy of a folder you know.
When you compare classic Mac files, check both parts. The **data fork**
holds ordinary file contents. The **resource fork** can hold menus, icons
and even code. Two files with the same sizes can still differ.

## First use

| I want to… | Start here |
| --- | --- |
| Find out what fills a disk | [SheepDisk](#sheepdisk) for a map or [SheepShell](#sheepshell) for a command prompt |
| Copy an application and check its contents | [SheepCommander](#sheepcommander) to compare folders, [SheepArchive](#sheeparchive) to pack and restore a file |
| Edit a script and find the saved copy | [SheepEdit](#sheepedit) to edit, [Scout](#scout) to search and reveal in Finder |
| Inspect memory use | [SheepMonitor](#sheepmonitor) |
| Download or install a package | [SheepFetch](#sheepfetch) to verify a download, [SheepPkg](#sheeppkg) to install it |
| Edit a photo without a helper | [NativePhoto](native-photo.md), a standalone experiment for blending and saving JPEG, PNG and BMP images |
| Check a print job before delivery | [PressCheck](#presscheck) to compare files, [PressView](#pressview) to review the report |
| Listen to a clip or run a show | [WaveDeck](#wavedeck) for one track at a time, [CueSheet](#cuesheet) for a sequence with notes |
| Run a compiled AppleScript | [ScriptDeck](#scriptdeck) |
| Practice recovering an interrupted installation | [TimeCapsule](#timecapsule) |
| Batch-filter 24-bit BMP images (opt-in Rust PPC) | [SheepBatchImage](batch-image-converter.md) |

**Before upgrading or rolling back**, close the apps and move working
files outside Installed. The manager rotates entire application folders.
Scripts, downloads and restored files left there can move into Previous
or Retained. Preserve Installed:Vault with its journal and pending work.
See [upgrade instructions](updates.md#try-it-on-a-disposable-mac) and
[what happened to older scripts](family-review.md#release-priorities).

## Working with files

### SheepDisk

Press Return on a folder to look inside and Command-U to go back.
Command-Y starts a [search in Scout](search.md) from the selection.

1. Choose a folder with Command-O or drop it on the window. Wait for the
   scan to finish. An interrupted scan shows partial logical byte counts.
2. Press Command-F to cycle between both forks, data only and resources
   only. The heading above the bars names the measure. Percentages round
   independently, so compare exact byte counts to break a tie.
3. Press Return on a folder to descend, Left to go back or Command-E to
   reveal the selection in Finder. Command-M switches to the map. Select a
   small tile to see the sizes that do not fit inside it.

Command-J toggles the inspector. Command-S exports the current view.
Use Command-B to save a snapshot and Command-L to open one for a
[later investigation](investigations.md). On SheepStation, Command-I
queries [Station Disk Info](native-station.md) and Command-H sends the
current rows when authorized.

### SheepShell

Try `ls --forks` to see both forks, `df -h` for available disk space
or `help` for the command list. Commands use the guest File Manager.
They cannot run host programs.

Drag a folder from Finder to start a [recursive scan](disk-usage.md).
Once it finishes, Command-D reveals the largest file and `map` opens
the result in SheepDisk. Try [`station`](native-station.md) for optional
image details.

#### SheepShell worksheet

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

### SheepCommander

To [copy a group](commander-compare.md#copy-a-group), Command-click files
or press Command-A. Use Command-N for a new folder and Command-M to rename.

1. Choose folders with Command-L and Command-R. Each pane scrolls
   independently. Click a heading, press Tab or use Left and Right to
   switch the source. Check the copy direction above the panes.
2. Select one file. Command-J toggles [Comparison](commander-compare.md).
   **Sizes** means the name and both fork lengths match. Command-V compares
   the bytes and Finder details. Refresh clears those results.
3. To copy, press Command-K. Choose different folders and wait for a
   complete destination listing. A question mark means the other listing
   is incomplete. Copy refuses an existing name.

### SheepArchive

For a directory tree, follow [Pack and restore a folder](archive-folders.md).

Try packing a copy of an application in a writable Inbox. Keep the
destination outside Installed.

1. Choose **Source** and select the file. Command-P creates an uncompressed
   `.shp` beside it, with both forks and Finder metadata.
2. Select the archive and press Command-V to check it. Command-J toggles
   [File Information](archive-recovery.md). After a successful pack, check
   or restore, the inspector describes the enclosed file. The list always
   describes the files on disk.
3. Choose an empty **Target** such as Restored and press Command-R. The
   first restore asks for a destination if you have not chosen one.
   Restoring again leaves the existing copy intact.

A matching digest checks integrity. Only open archives from trusted sources.

### SheepEdit

Open a plain MacRoman text file with Command-O. Try Command-F to find a
word, Return to select a match, then Escape to return to the document.
Type the replacement. Command-S updates the file. To keep the original,
use **Save a Copy** (Command-D) and choose a new name. The title
changes to the copy and the original stays intact. [Scout](#scout) can
find the new file on the Desktop. See [Edit a text file](editor.md) to
replace all matches, reopen recent files or run a script.

- **Drop a file.** Close any Open or Save dialog and save modified text
  first. Drag one Finder file of type `TEXT` onto the white source pane.
  Wait for the outline. The gutter, controls and Find & Line palette are
  outside the target. Use Command-O for untyped text or when drops are
  unavailable.
- **Check the limits.** The outline checks file information. On release,
  SheepEdit checks the contents against the 24 KiB and 900-line limits.
  A failed read leaves the current document intact. Drops do not accept
  folders, aliases or groups of files.
- **Undo or discard.** Edit > Clear removes the selection without copying
  it. Undo applies to the document and is unavailable while typing in
  Find or Line. File > Discard Changes restores the last saved text after
  confirmation.
- **Leave the document.** New, Open, Close and Quit ask about unsaved
  edits. Cancel returns to the editor. Even after Don't Save, cancelling
  Open keeps the edits. Closing the only window quits SheepEdit.
  A Quit Apple event cannot discard unsaved changes.

#### SheepEdit source navigation

- Click a gutter number to select a source line. An unnumbered continuation mark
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

### Scout

Scout checks up to 256 catalog entries per scan. Click
**Desktop** (Command-D) to search the startup disk's Desktop folder. This
keeps the name, channel and fork filters. Finder can show desktop items
from several disks together. Press Command-U to include subfolders.
See [Find a large file](search.md) to filter by size or date and open a
result in SheepCommander.
**Folder...** (Command-O) chooses another location.

Command-1 through Command-4 choose All Files, Documents, Applications or Resources.
Name matching ignores ASCII case. Command-F selects the name field and Escape clears the text. Command-B
requires both forks to contain data. Use the arrow keys to select a result
and Command-E to show it in Finder.

- **Preview** (Command-P) follows the selection. Scout samples at most
  512 bytes from plain TEXT files while the palette is open. It skips
  aliases and hides samples with nonprinting bytes. Use Rescan after edits.
- **Save Search** (Command-K) keeps up to four sets of criteria in the
  system Preferences folder. Show Saved Searches with Command-J. Click a
  saved row to apply all its filters and subfolder setting to the current
  folder and rescan. To free a slot, apply it and choose File > Remove
  Current Search. This leaves the matching files alone.
- **Export** (Command-S) writes a text report of the current matches.
  This is a snapshot. To run the search again, use the saved criteria.

## Managed utilities

### SheepMonitor

For the live dashboard use the managed SheepMonitor or `MonitorLive.bin`.
The ordinary suite includes a practice build. The two practice versions
in Vault are for [TimeCapsule](#timecapsule).

- Select a process with the mouse or arrows. Command-J toggles Memory and
  Command-H toggles Activity History in the live dashboard.
- Press Space or Command-P to pause. Command-R takes a fresh sample,
  Command-T changes the sort order and Command-S exports the snapshot.
- The display covers up to 128 processes. Partition bars scale to the
  largest sampled process. Reported free memory can exceed the partition.
  Active ticks accumulate over time and do not give a CPU percentage.

### SheepFetch

To check a download before installation, follow
[Review a package in SheepArchive](package-handoff.md).

Use a trusted Fetch List from a source independent of the download.
Check the destination before starting a transfer.

1. Open a list with Command-O. Each tab-separated row contains a filename,
   byte count, SHA-256 digest in hexadecimal and complete URL. Allow up to
   32 rows, 16 KiB per list and 16 MiB per file.
2. Choose **Save in...** or use `Documents:SheepFetch:Downloads`.
   If a custom folder moved or went offline, reconnect the volume and
   select it again. Web downloads need networking and URL Access. Modern
   HTTPS sites may be unavailable.
3. Press Command-R to download. A green result means the length and digest
   match. Read the operation status separately to confirm the save.
   Command-V checks a local copy, even on a locked volume.

For an offline transfer, open a trusted Sheep Depot disc with Command-H,
import a package with Command-R and verify with Command-V. SheepFetch checks
the whole file. SheepPkg checks the payload against its internal trailer.
Neither establishes who supplied it.

### SheepPkg

For managed apps, follow [Software Update](updates.md). Keep Sheep Update,
SheepPkg, Packages and Installed together. On the update disc choose
**File > Advanced** for the manual controls. Standalone SheepPkg opens
directly in manual mode.

For a [manual trial](depot.md#try-it-safely), quit all running copies of
SheepMonitor. Use a copy of Vault as the catalog. Choose a separate empty
target away from installed apps and their sources. Select a row, Verify,
then Install. The two versions share a name and creator code. Click
**Roll Back** to undo an upgrade. Command-B is available only in standalone
SheepPkg. Use only trusted packages. The files are unsigned.

## Rehearsal and recovery

### WaveDeck

To use part of a recording in a show, [send a selection to CueSheet](wave-handoff.md).

Command-O adds a PCM WAV. The playlist holds one generated track and
seven session files, each up to 524,288 frames and 3 MiB. Space plays,
resumes or stops. Command-H pauses. Command-J toggles Playlist and
Command-M toggles Stereo Levels.

#### WaveDeck listening controls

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

### CueSheet

Keep Player and Cues side by side. Open CueSheet in Player. Bell should
be armed and the status should read “All WAV headers checked. Press Go
to start.” If a cue is offline, check the Cues folder. Command-K selects
the first missing cue.

- Command-G plays the armed cue and arms the following cue unless Hold
  is on. The left display and note editor follow the armed cue. The
  right display follows playback. Command-Y arms the live cue without
  restarting it.
- Command-M toggles Stage Monitor. During playback it shows the live
  note and estimated time remaining. When stopped it previews the armed
  note. Escape stops playback.
- Command-E edits a note, Return ends editing and Command-U moves a cue
  up. Command-S saves a new linked copy. Keep the WAV files available.
  Stop playback before closing a modified list. Cancel keeps edits.
  CueSheet refuses a Quit Apple event with unsaved edits.
- If a link breaks, Command-R looks for missing clips in a selected folder.
  Use Command-K to check the links before saving. See
  [Moving a CueSheet show](cue-recovery.md).

### ScriptDeck

To work with a text script, [start in SheepEdit](editor.md#run-a-script-and-find-an-error).

Run only scripts you trust. They use the guest's permissions.
Command-period requests cancellation when the script cooperates.

1. Press Command-N to create and select `Rehearsal.scpt` without running
   it. Check the script name and press Command-R to calculate a 24-cue
   schedule in 30-second steps.
2. Use Previous and Next to read the result without running the script
   again. Command-C copies the retained pages together. Command-S saves
   the result and diagnostics, including failures. Export keeps up to
   1,023 bytes without the extra line breaks used to fit the display.
3. Use Up and Down to change which of up to 16 compiled scripts will run.
   Left and Right browse the last five reports without changing the Run
   target. Check the script name and run number. Save important results
   before quitting.

**Open or create scripts.** Command-O opens a compiled script. The chooser
rejects plain TEXT files without a resource fork, including exported reports.
Other files can still fail to load. Command-M simulates a component failure.

New examples go in `Documents:ScriptDeck` on the system disk. ScriptDeck
creates the folder on first use. If a file blocks creation, rename it in
Finder. Older examples stay in place, including in Previous or Retained.
Finder opens newly created scripts for review. Choose Run separately.

| Shortcut | What it creates |
| --- | --- |
| Command-E | Seven small examples |
| Command-I | [Investigation.scpt](investigations.md) for SheepDisk |
| Command-T | [TreeReport.scpt](disk-usage.md) for a recursive scan |
| Command-F | FolderReport, which asks for a folder and reports counts, known bytes and unknown sizes for up to 256 direct children. Start SheepShell first so AppleScript can find it by name. |

**Inspect a dictionary.** Command-D reads a trusted application's resource
fork without sending the displayed events. Command-J toggles the
dictionary. More cycles through groups of commands. Select a row to see
its argument and return type. Copy Name copies just the verb.

The reader handles the family's static English v1 single-suite command
table in resource `aete` 0, up to 32 KiB and 32 verbs without named
parameters. It cannot interpret class tables or request dynamic terminology.
An unsupported dictionary clears the previous verbs.

### TimeCapsule

Use the two practice SheepMonitor packages supplied in Vault. For a file
you packed yourself, use [SheepArchive](#sheeparchive).

1. Press 1 then I to install the first release.
2. Press 2 then S to stage the second. Quit and reopen TimeCapsule, then
   press R to finish the interrupted installation.
3. Alternate 1 and 2 with I to create six entries. Older and Newer move
   five entries at a time. Browsing leaves the current installation and
   selected release unchanged. Refresh returns to the newest page.

#### Preview a restore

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

## Print handoff

### PressCheck

1. Choose a local folder with Command-O. Escape pauses the scan and Space
   resumes it. The first complete scan becomes the in-memory baseline.
   Allow up to 4,096 entries and 32 directory frames.
2. Change a file and rescan with Command-R. Command-J cycles through
   changes and risky aliases. Check a rename under both names. Paths
   match exactly, so even a capitalization change to a folder can add
   and remove paths throughout its subtree.
3. Command-M opens File Info to compare baseline and current byte counts
   and hash prefixes. The footer shows the selected path and prefixes
   for data and resource forks in that order. Change detection uses the
   full digest.
4. Command-S exports a tab-separated manifest with both SHA-256 digests.
   Removed paths follow the live entries. They show blank live sizes,
   export baseline values and do not contribute to current totals.
   PressCheck warns if the saved file exceeds PressView's limits.
   Command-B replaces the baseline with the current scan.

### PressView

Open the PressCheck report with Command-O. The optional viewer accepts
Classic Mac carriage-return line endings, up to 1,000,000 bytes and
4,096 rows including removals. Keep the SDK License with the viewer.

In this example, Browse opens on page 1. The heading says **2 to review**.
You can jump straight to the first finding without scanning every row.

![PressView showing the East folder selected on page 1 of a 43-item report](https://media.allaboutken.com/n/sheepstation/apps/pressview-browse.png)

Press Command-J. Details opens on page 2 and identifies the added file
as `West:revision.txt`. Check the location before deciding whether the
addition belongs in the job.

![PressView Details showing the added file revision.txt in West with 294 data bytes](https://media.allaboutken.com/n/sheepstation/apps/pressview-details.png)

- Press Command-J again for the next change or risk, even outside
  Favorites. Both apps flag external and unresolved aliases and alias
  chains even if the bytes match. Removal takes priority over an earlier
  alias warning.
- Command-[ and Command-] page through 32 rows at a time. Each page keeps
  its selection and scroll position for this session. The compact window
  keeps both fork columns. Command-T toggles native and ClassicUI buttons.
- Mark favorites in Browse. In Favorites, compare relative paths to tell
  identically named files apart. This list has no paging. Details shows
  the selected location.
- Check the report name in the title. Opening a valid report resets
  favorites and page positions. A rejected file, including a report with
  repeated identical paths, leaves the current report and favorites intact.

Format checks cannot authenticate a report or reread source files.
Neither tool checks page layouts, fonts or embedded images.

## Companion files

Keep Player beside Cues and TimeCapsule beside Vault. Use a fresh Vault
when changing the pinned payloads. Keep each old journal in its original
Vault. A malformed record or incomplete draft can block writes. Recovery
covers verified Draft and Ready folders without a power-loss guarantee.

The [package generator](../apps/TimeCapsule/vault.py) builds
`Vault/Monitor 1.shp` and `Vault/Monitor 2.shp` from SheepMonitor and
MonitorUpdate. It pins the expected SHA-256 values in TimeCapsule. The
package header uses January 1, 2000 to avoid compiler clock differences.
Finder bundle flags accompany icons. Keep MonitorUpdate out of user-facing
app lists. See [Software Update](updates.md) for accepted earlier pairs.

### Phase C recovery tools

For the recovery trials, see [comparing folders](commander-compare.md),
[choosing a restore folder](archive-recovery.md), [repairing cue links](cue-recovery.md)
and [recovering a download](depot.md#try-it-safely).

## Shared design

The [PowerPC family](../family.cmake) uses the classic Toolbox. Most apps
share the LabKit event loop. SheepEdit and CueSheet share document hooks.
[Family.h](../kit/SheepKit/Family.h) supplies headings, dividers, a keyed
legend and a status strip. PressView uses ClassicUI. See the
[design system](application-design.md) for window behavior. On compact
desktops the Kaleidoscope registration reminder can cover lower controls.

The separate [SheepOverview experiment](sheep-overview.md) switches
applications and cooperating documents. It is a private build outside
the managed suite.

## Validation

For a new candidate, [record the revision and tools](regression.md).
Exercise its workflow on disposable files, verify both forks where
applicable and keep guest captures outside source control. The original
host-specific paths in PressCheck and ScriptDeck were removed. Include
the chooser, script compilation and script execution in guest tests.
When changing SheepShell's Apple Event vocabulary, regenerate the
dictionary with `python3 apps/SheepShell/dictionary.py`.

### Guest observations from 16 December 2026

The 16 December 2026 trial used disposable Mac OS 9.2.2 guests with ROM v02.28. Platinum at 1024 by 768 and Onyx at 640 by 480 exercised the console, the measured-tree handoff and playback display. The Onyx reminder obscured some lower controls. The final narrow-tile adjustment ran on Platinum. Audio used the dummy driver. Audibility and real PowerPC timing remain unmeasured.

Finder selection verification requests the alias with the selection, checks a single returned file and compares its volume, parent and name. The older two-event lookup failed for a folder copied to the desktop on the Platinum guest.

On 16 December 2026 the file utilities ran in isolated Mac OS 9.2.2 guests with ROM v02.28. A compact Onyx trial exercised a same-size mismatch, verified copying, duplicate refusal, independent scrolling, search, a line jump and saving three lines. Platinum exercised an application-channel export. Independent disk reads checked the copy and saved content. The final Platinum build also showed a wrapped comment followed by the correct third line and verified Finder selection from the desktop. Onyx repeated Finder selection from the managed Scout installation. The registration reminder still overlaps lower controls. Physical Macs remain unmeasured.
