# Regression and migration guide

## Host checks

From a clean local commit, complete the [host checks](../README.md#build-and-test)
and cache the pinned compiler. Run `make regression` from Apps. It creates
two temporary local clones under build at the same commit, then discards
them. Existing out directories stay untouched.

- Both builds run the fixture and stream tests, package CueSheet, the default
  14 applications and their native installer, and check all packaged
  application and document icons.
- The [CueSheet packager](../tools/package.py) starts in a fresh staging
  directory. It reads back both forks, file type, creator, flags and three
  generated clips from HFS before [adding a driver-free partition map](../tools/disc.py).
- Changes to disposable copies of the disc, application and manifest must
  fail for the expected reason. The final comparison checks both forks,
  Finder metadata, build tool versions in the manifests and generated clips.

To compare CueSheet alone, run `make package` in two clean checkouts of
the same commit. Run `python3 tests/compare.py FIRST/out SECOND/out`
with the two output paths. The MacBinary header stores creation and
modification dates at offsets 91–98 and their header CRC at 124–125
(zero-based). The comparison validates both CRCs and rejects changes
elsewhere in the file. On the disc it permits only creation and modification
dates in the two HFS master directory blocks and in catalog file and folder
records. A catalog split can leave a copy of the empty Player directory
in unused leaf space. The comparison recognizes only the complete empty
Player entry following the 54-byte directory thread in the first leaf's
free space. Its two dates must both match the live directory's creation
time, and the parent, name and directory ID must agree. Other unused
bytes must match. The report counts changed bytes by record type. Run
`python3 tests/corruption.py` after packaging to check that changes outside
these fields still fail, even alongside legitimate date differences.

The compiler probe requires the generated `TEGetPoint` Point-result declaration
to compile as C/C++ at O0/O2 on both architectures, without a local override.
Compilation does not establish runtime compatibility. Keep native TextEdit
geometry and application guest observations separate from these checks.

For PressView use two independent clean checkouts of the same commit. In each, run `CLASSIC_SDK=/path/to/classic-sdk make extended`. In the first checkout set `second` to the other checkout path and `digest` to the first build’s trusted manifest SHA-256.

```sh
python3 tests/suite.py out/extended --negative --pin "${digest:?Set the trusted manifest digest}" --compare "$second/out/extended"
```

Record hashes for each delivered image. Comparing payloads allows the envelopes to differ. Check the [artwork procedure](artwork.md) separately when changing a master. A successful host run leaves guest behavior unmeasured.

## Application migration

1. List authored sources, original resources, creator and file types, dependencies, licenses, fixture inputs and working limitations. Remove lab paths, host-share requirements and private SDK material. Keep optional projects separate.
2. Select the SheepKit event loop, use the narrow PPC overrides and add the target to the appropriate build file. Keep app-specific logic local until the next consumer demonstrates the need for sharing.
3. Declare the application and any companions in [suite packaging](../tools/suite.py). Check layout, case, both forks, distinct creator codes, Finder flags and generated resources. Exclude alternate test builds and helper tools. Document the first useful task in [family.md](family.md).
4. Run the host checks above. Use an owned guest and disposable writable fixtures for the following checks. Preserve the prior candidate. Keep private captures, IDE files and disks outside Git.
5. Record results for that revision. Carry a failed attempt and its retry separately. Report partial coverage explicitly and link follow-ups before closing a tracker.

## Guest checks

For each appearance use a separate writable Mac OS 9.2.2 clone. Record guest version, ROM, memory, theme, source commit, manifest digest, image SHA-256, network and host-share settings. Give the target a distinct name. In Finder copy the complete Applications folder into an empty location, eject the disc, confirm the absence of a Unix volume and launch from the copy. Never replace a system Applications folder. Use the same image on Platinum and Onyx.

| Workflow | Required observation |
| --- | --- |
| CueSheet | Follow [the document and audio procedure](guest-test.md) using Applications/Player and Applications/Cues for suite media. Test Finder open and drop, Hold after relaunch, recent scores, missing sound recovery and [long playback](stream.md). Keep test media separate. |
| ScriptDeck | Run Rehearsal twice. Save the second report. Select Answer and browse back to that report. Try opening the saved text report as a script. Check that the target and viewed run stay put. Read SheepDisk, copy the last verb and check for `map status`. Save again and compare both reports byte for byte. Run should now return 42. Check an unsupported dictionary clears the verbs. Stop Loop with Command-period. Copy LongResult into SheepEdit and compare its 1,023 retained bytes with the export. |
| SheepShell, SheepDisk, ScriptDeck | Compare the direct-child report to known inputs. Check logical fork sizes and Finder reveal. Cancel a long scan and retry. Use [the investigation procedure](investigations.md) to check handoff, baseline changes and scripted selection. |
| SheepMonitor and Scout | Refresh and pause a live process list. Search for a known name, verify the result set and reveal the intended file. |
| SheepEdit and WaveDeck | Confirm search selection and line jump in a known file, then reopen the saved copy. Play a known WAV and a generated tone and record exact output where possible. |
| PressCheck and optional PressView | Put identically named files on different pages of a job with over 32 rows. Swap equal-length resource forks and rename a third file. Check both changed digests in File Info, one addition and one removal. Export, accept the baseline on the removed row, then rescan for zero changes. Cycle the same four rows with Command-J in PressView. Favorite both names and check their paths survive an invalid Open. |
| SheepCommander and SheepArchive | Compare original, copy and restored file by both forks, type, creator and flags. Repeat with a collision and corrupted package. Verify existing files remain intact. |
| SheepPkg and TimeCapsule | Use separate empty targets. Install, upgrade and roll back. Verify the receipt and both forks. Quit after staging, relaunch and recover. Distinguish staged recovery from interruption during a write. |
| SheepFetch | Offline, [check palette restoration](#sheepfetch-palette-restoration) and reject an invalid list. In a separate controlled session use a trusted endpoint and independent length and SHA-256. Test a mismatch, then a good download. Require terminal completion as well as exact bytes; exercise the final empty buffer and confirm a stalled or empty delivery does not reset the timeout. Cancel a transfer and retry, checking cleanup and existing files. Record actual network settings. |

Check keyboard navigation, disabled controls, long names, narrow layouts and custom content under each appearance. Quit normally, confirm guest shutdown and review error transitions. Recheck the input image digest.

### SheepEdit replacement saves

Use disposable plain-text fixtures. Open one, change its text and lock the
original in Finder. Save must fail, preserve the original bytes and leave
the edited document modified. Cancel an overwrite choice and check the same
state. Unlock the original and retry; after shutdown verify the saved bytes.
Check a destination already held open for writing separately. Host doubles
cover denied exclusive access and close failures after exchange; those do
not establish every filesystem or concurrent-writer behavior.

### Failure and recovery checks

Choose the failure you need to reproduce. Each guide includes the retry
and the evidence to keep.

- [Refuse a name collision and recover a staged update](recovery-guest.md)
  in SheepCommander and TimeCapsule. Compare the files after shutdown.
- [Reject a damaged archive](archive-failure.md) before restoring a good
  copy in SheepArchive.
- [Keep the queue after an invalid list](fetch-failure.md) and catch a
  same-length local edit in SheepFetch with networking off.
- [Clear a departed process](live-guest.md) in the live SheepMonitor build.

### Compact desktop checks

At 640 by 480 in Platinum and Onyx, try the affected app’s primary task
with its palettes open. Close **all** its palettes together and repeat
from the same starting state with fresh copies of the fixtures. For apps without an
example below, choose a [first task](family.md#first-use).

Choose a capture procedure for the task you want to check.

- [Find, compare and restore files](utility-guest.md) with Scout,
  SheepShell, SheepCommander, SheepArchive or TimeCapsule.
- [Run a script, play audio or check an edit](compact-guest.md) with
  ScriptDeck, CueSheet, WaveDeck, SheepEdit or PressCheck.

Record each pass [separately](#per-run-record). Name the target, the action
and the result you could see in the document. If you have to reopen a
palette to finish or confirm the outcome, record where you got stuck.

- **SheepDisk.** Scan a folder with two files whose different byte counts
  round to the same share. Identify the larger file by its exact size.
  Cycle through both forks, data and resource. Check the column heading,
  sort order and selected row contrast. For a known two-byte difference,
  [build a test disc and follow Sample](disk-guest.md).
- **SheepEdit.** Create a plain text file named Dispatch.txt. Open it and make an edit. Save a Copy should
  suggest Dispatch copy.txt. Cancel and check the document title and edits.
  Try an existing destination.
- **WaveDeck.** Compare a 16-bit mono square wave at +/-2048 with silence
  and stereo. Expect one M lane with visible height for the wave and separate
  L and R for stereo. In the open pass, pause, hide the playlist and resume
  from the same place.
- **PressCheck.** Check for dashes before choosing a folder. Scan an
  alias-free folder and check for zero risks. Change one file, rescan with
  Command-R and use Command-J to find its path. Compare it with the file
  you changed.
- **ScriptDeck.** For each pass start with an empty library and no
  `Documents:ScriptDeck:Rehearsal.scpt` on the disposable guest. Check that
  the suggestion
  works without selecting a row. Create the [Rehearsal sample](family.md#scriptdeck)
  with Command-N. Confirm the target, run it with Command-R and page through
  the report to find cue 24 at 690 seconds.
- **CueSheet.** With Bell armed and Hold off, press Command-G. While Bell
  plays, check that the right display shows Bell and the left shows Crossfade armed.
  Press Escape and confirm playback stops.
- **SheepFetch.** In the [controlled network session](#guest-checks),
  use a trusted [Fetch List](family.md#sheepfetch)
  and an empty destination. Select a file and press Command-R. Check for
  “Downloaded and verified” and confirm the file in Finder. Return to SheepFetch,
  press Command-V and check for “Verified local file”.

## Per-run record

Copy this table to the private evidence directory. Use one row per attempt.

| Build and image | Guest and theme | Task and fixture | Expected | Observed and evidence path | Outcome and follow-up |
| --- | --- | --- | --- | --- | --- |
| | | | | | |

## Review corrections

An omitted pin is a local consistency check. An explicitly empty pin now fails. The suite verifier checks the actual directory, rejects extra entries and symlinks, and reconstructs SHA256SUMS from the manifest. Move unrelated files out of the suite directory before rebuilding. The two-build check now compares both Monitor package inputs and the first 32 KiB of both partitioned discs. These checks cover known inputs and repeatability. They cannot authenticate a publisher or prove that a Mac can read a disc. Separate build and verify commands prevent parallel Make from starting verification early.

## Phase C managed inbox

For the historical SheepFetch 3 test, build the updater from `c921007`. The [four upgrades](#phase-c-recovery-results) were observed in that trial. For a new run, compare the installed receipts with the versions in the [catalog being tested](../updates/catalog.py).

Use a disposable guest with all fourteen releases from `6edb693` and eight
ScriptDeck examples in Documents. Follow the [update guide](updates.md#native-family-update).
Use a controlled Sheep Depot containing Monitor 1 and 2, plus a third
entry with one changed byte and the original checksum.

1. Before downloading, open Command-H in SheepPkg and refresh. Require zero
   rows and disabled Install, even with a populated adjacent Packages folder.
2. Upgrade only SheepFetch. Open the Depot in the installed copy. Cancel
   Save in, then try an empty read-only folder. Reload must preserve the
   selection. Relaunch to restore the default.
3. Download both good packages. Repeat one download and verify the original.
   Reject the altered entry. Check for stray temporary files after shutdown.
4. Command-H in SheepPkg must show only these two releases. Check Manual Apps
   as the target. Verify and install 1, upgrade to 2 and roll back. The
   managed Monitor must remain at 4. Shut down and record both forks of
   every workspace file and managed app together with the receipts.
5. On a clone, roll managed SheepFetch back to 2 and reinstall 3. Reopen
   the two downloads in SheepPkg and verify them in SheepFetch. Compare
   both workspaces, the previous Fetch installation and all managed receipts
   against the first audit and the two trusted catalogs.

## Phase C recovery results

The private Platinum 1024 by 768 trial used the exact application forks
from the four new packages. Two 84,842-byte data forks were identical.
The 2,929-byte resource forks differed by one byte. SheepCommander showed
Res diff for this pair and Data diff for abc versus xyz. A copied editor
matched both forks. Refresh cleared the verification marks.

SheepArchive preserved a verified selection after cancel, refused optical
media and restored the expected 76,149 data bytes and 2,936 resource bytes
into a writable folder. Repeating Restore preserved the existing file.
SheepFetch detected a destination renamed in Finder. CueSheet left two
different Bell.wav sources unresolved, then repaired a different three-cue
show from two folders. The saved copy reopened. All three paths, notes and
the cue order matched the stopped disk. Sound Manager used dummy output.

The 640 by 480 Onyx upgrade from the SheepFetch 3 trial offered exactly
SheepCommander 3, SheepArchive 3, SheepFetch 4 and CueSheet 3. Recheck
offered none. The stopped-disk comparison verified the active 14 apps,
four previous releases, their receipts and both forks of 14 workspace
files against the earlier disk or trusted package bytes. SheepFetch
verified a file on an optical volume, refused a write, reported the
missing volume after Finder ejected it and verified a local file after
reselection. Ejection happened between transfers. Neither mid-transfer
removal nor physical Macs were measured. Both guests ran Mac OS 9.2.2
with v02.28, guest-controlled memory, networking and host sharing off.

## Portable suite CI

The Portable suite workflow runs on clean Ubuntu runners for pull requests and
pushes to main. It checks the Retro68 digest format, pulls that image, then
runs the compiler without networking. Docker writes as the runner so the
temporary checkouts can be removed. To reproduce the ownership check on Linux
with the image cached, run `make regression DOCKER_USER="--user $(id -u):$(id -g) -e HOME=/tmp"`.
The workflow uploads no images. It covers the portable suite, the installer and the [guest tools bundle](guest-tools.md).
Extended builds, managed catalog illustrations and guest tests remain separate.

## Release rehearsal

1. Use a fresh clone of the reviewed revision. Run `make doctor`, `make regression`
   and `make suite setup` without Assets. Check the two `SHA256SUMS` files in
   their own directories. Each contains a file named `Suite.dsk`. Keep the
   suite and installer in separate directories throughout delivery.
2. Record the full source revision, compiler digest and manifest digest for
   each image. Require a clean build. Keep each manifest with its matching
   image and checksums. Compare both forks, file types, creators, Finder flags
   and generated WAV hashes across builds. HFS dates can change the image
   digest even when installed payloads match. Pin the exact image tested.
3. Use the complete CueSheet image for the sample show. A lone MacBinary
   application omits its companion audio. For managed delivery follow the
   [separate build](start-here.md#2-choose-one-delivery-path) and record the
   SDK and Assets revisions. Verify the [catalog](update-feed.md) independently
   of the wrapper's whole-disc checksum. Confirm that the disc contains the
   original catalog illustrations and the current Classic SDK and Yoga notices.
   Keep proprietary installers and raw guest evidence outside the release.
4. On a disposable writable copy, check four offers and temporarily rename
   the second package in Finder after checking. Require a missing-file error
   and one completed install. Shut down, reboot, restore the name and check
   again. Verify the first application and receipt survived. Start the rest,
   press Escape during transfer, then choose Check Again. Completed items
   should stay installed. If cleanup failed, inspect the staging and retained
   folders before retrying. Never replace the whole Installed folder.
5. Finish the batch. Verify no remaining offers, exact receipts and both forks
   against the catalog and packages. Record the guest version, appearance,
   disc digest and results. Cooperative cancellation does not test a power cut
   during replacement. Keep those claims separate in the release notes.
6. Require owner approval of the release revision, contents, checksums and
   distribution rights before tagging or uploading. Retain the prior trusted
   image and pin together for recovery.

### SheepEdit focus and menu state

Try both the Find field and the document. With no selection, Cut, Copy and
Clear should be dimmed. Select text and check all three again. Copy a word,
select a different one and Clear it. Undo should restore the document
selection. Paste should insert the copied word. With Find focused the
document Undo button and menu command should both be disabled. Escape
should return focus to the document. Check the focus ring after switching
applications and back, including at 640 by 480 in Onyx.

### SheepEdit changes and document identity

At 640 by 480 in Platinum and Onyx, open a known file. Compare the title
bar and the source name. Edit a line, then try New, Open, the close box,
Command-W and Quit. Escape must retain the edits and Undo. Try Save,
then cancel the destination dialog or try an existing name. Verify the
original file and the edited buffer separately. Save to a fresh name and
reopen it. Check the title, contents and clean state. Choose Don't Save
before Open and cancel the chooser. The next Close must still ask.
Send Quit twice by Apple event to a modified document in SheepEdit and
CueSheet. Neither attempt should prompt, arm a discard or quit.

### SheepEdit Finder drops

Repeat in Platinum and a Kaleidoscope scheme such as Onyx, including the
compact window. Start with Finder in front and a clean source document.

1. Drag one saved SheepEdit copy across the toolbar, Find field, gutter,
   source and scrollbar. Only the source should outline. Leave, reenter
   and cancel. Check for stray outlines, changed selection or stolen focus.
2. Drop on the source with Find focused. Activate SheepEdit and type.
   Verify the new title, text, caret, line count and scroll position against
   Command-O. Undo must never bring back the previous document.
3. Edit, cancel Discard Changes, then drop. Verify the edits, selection
   and Undo survive and the next Discard still requires confirmation.
   Try again behind both Open and Save dialogs, then cancel each dialog.
4. Try multiple files, a folder, alias, application, untyped file and a
   24 KiB + 1 byte file. Expect no outline or replacement. Try a TEXT file
   containing NUL and one with 900 returns. Expect a read error on release
   and unchanged contents. Retry with a valid file, quit and relaunch.
5. Where DragLib is unavailable, confirm launch, Command-O, Finder Open
   Documents, Find Previous and Save a Copy still work.

### Everyday tasks across apps

Use a fresh writable copy of Applications. Follow the [search](search.md),
[script](editor.md#run-a-script-and-find-an-error), [audio](wave-handoff.md)
and [package](package-handoff.md) examples. Check the selected file in
each receiving app before starting a copy, run, playback or installation.
Repeat with the receiving app already open. Move the companion aside in
a disposable copy and check that a failed handoff preserves your work.

Try [group copying](commander-compare.md#copy-a-group) with a name conflict
and [folder restore](archive-folders.md) with an occupied destination.
Compare both forks of the originals after the refusals.

### Focus and command ownership

Repeat at 640 by 480 in Platinum and Onyx with a private writable copy
and a read-only disc. Record the focused control and the result separately.

- In CueSheet play the first clip and edit the second armed cue. Quit
  during playback. Confirm the note remains and Stop works. After Stop,
  cancel Save from the close question. Close must ask again. Save to a
  fresh name, relaunch and compare the title and note. Try Open Recent
  over modified work and cancel before allowing a replacement.
- In Scout press Command-3 and type a known fragment. Select, copy, cut,
  then paste. Compare result counts. Switch channels and try Escape.
  Change applications and check the ring leaves the inactive field.
- In SheepShell select a transcript row. Inspect Edit and try Command-X.
  Paste the Scout fragment. Verify the transcript survives, the field has
  focus, no command ran and the status no longer reports a selected row.
- In Commander use Tab and both horizontal arrows. Compare the direction
  and destination to the folders you chose. Check empty panes, folders,
  identical locations and collisions. Copy a two-fork file, then verify
  it. Repeat against a locked volume and check the error and destination.

For a focus regression, copy more than 44 characters and focus SheepEdit
Find. Paste should be dimmed until the Clipboard fits. Switch to Finder
and back. The focus ring must follow activation. In Commander choose
the same folder on both sides. Check that the hint agrees with the
disabled Verify command, including while a transfer is busy.

### MonitorLive selection and floating windows

[Build the two-app trial disc](live-guest.md#make-the-two-app-disc) for
the live dashboard and SheepCount.

1. Launch the live build, open Activity History from Window and leave Memory visible. Click a different process once. Compare the highlighted name and both titles. Press an arrow key and repeat with the mouse. A working shortcut alone can mask a lost click.
2. Click Pause, Sort and Refresh with both views open. Sorting preserves the process serial number and the sample. Refresh takes one sample while paused. Resume starts a fresh chart. The graph shows up to 32 changes in cumulative active ticks, with elapsed ticks for the latest interval. Long gaps and counter resets start a new series.
3. Launch SheepCount from the Finder. Select it in MonitorLive and sort again. Quit SheepCount and verify that both views clear on the next complete sample. Select another process. Its chart must start fresh.
4. Check the same clicks with each view hidden and both hidden. Try Platinum and a second appearance. Keep process names, partition values and controls accessible when the windows overlap.

### WaveDeck playback and playlist

1. Show Stereo Levels and play Counterpoint. Check that percentage text
   remains readable beside both full and empty segments. Hide both palettes
   and check that Stop, Pause and keyboard transport still work.
2. Add a short WAV with distinct notes. Reopen the same file and check that
   there is still just one row for that path. Select Counterpoint by clicking
   its title. Turn on Play next track and play. Capture both files and
   measure the silence between them independently of the player display.
3. On the first track, select a short range and check that playback ends
   there even with automatic advance enabled. On the second, drag across
   several notes, pause, cancel Add WAV and resume. Check the In and Out
   points, clock, note sequence and final sound. A frozen display alone
   cannot show whether the sound stopped.
4. Try a truncated WAV. Confirm the previous track remains playable.
   Remove a file from the list and check the original file is untouched.
   Repeat on Platinum and another appearance.
5. Switch to Counterpoint. In Finder, move the added WAV to another folder.
   Select its old row. Pause Counterpoint and use Command-D to remove the
   failed row. Check the playhead stays put and the moved file is intact.

### SheepEdit palette focus and source identity

1. Open a plain text fixture with two handlers, repeated words on one line
   and a wrapped source line. Never run the fixture. Type a query in the
   floating field. Verify the source byte count and dirty marker stay put.
   Check the line preview against the gutter. Test Next, Previous, a result
   click and Command-E on a selection.
2. Use Command-L to select the source line after the wrap. Verify that
   Previous is unavailable in Line mode. Replace the selection, cancel
   Save a Copy and undo. Compare the source bytes and selection.
3. Switch handlers using the toolbar and the bracket shortcuts. Preview
   an AppleScript example without making an edit. Insert it, verify the
   selection, then undo. At the document limit a refusal must preserve
   the source and undo record.
4. Type in the Find field and close the palette. Type one character and
   verify it reaches the source. Undo. Save to a fresh name on a private
   disk and reopen. Compare the saved bytes offline after shutdown.
5. At 640 by 480, search a 61-line file for a word starting at column
   55 on line 31. With Find over the document, check the selected word
   is visible. Move Find over it, then use Command-J. Check again with
   Find beside the document. For a short file with no scrolling room,
   move or hide the overlapping palette to inspect the match.

### SheepCommander comparison palette

1. Compare equal-length files with a one-byte resource difference. Verify
   must show matching data and different resources. A mismatch in data
   leaves the resource comparison unchecked.
2. Select an application found only on the left. Copy it and check both
   fork lengths and Verified. Try a case-only collision on a destination
   that treats the names as equal. After refusal switch panes twice.
   Check the warning and disabled Copy with Comparison open and closed.
3. Reverse direction and copy a different file. From and To swap without
   moving the folder columns. Check the same-folder refusal. Cancel a
   large transfer, retry and inspect both forks on the stopped guest.
4. Close Comparison, quit, reopen and restore it with Command-J. Check
   the primary commands and refusal text remain reachable at 640 by 480.

### SheepArchive selection and restore

1. Pack a disposable two-fork application. Compare the original with
   its parcel in the list. The inspector must distinguish a newly written
   digest from a successful read-back. Verify and compare all 64 digits.
2. Select a parcel with a single damaged resource byte. Check the previous
   result disappears. Verify and try Restore into an empty folder. Both
   should report a mismatch and hide the stored file details. Toggle File
   Information with Command-J and check the warning without the palette.
3. Return to the intact parcel. Restore, cancel a target change and check
   the completed restore still names the original destination. Retry and
   check a duplicate is refused. After shutdown compare both forks, Finder
   metadata and folder inventory independently.
4. Cancel a large pack, retry and verify. Hide the palette. Relaunch on a
   wider screen and reopen it alongside the list.
5. Verify an intact parcel, then use Finder to replace it with a different
   valid parcel under the same name. Try Restore twice into an empty
   destination. Confirm it stays empty until you verify the new parcel
   and restore again. Compare both forks with the replacement.

### PressView report identity and paging

1. Open a PressCheck report of more than 32 entries with a change near
   the end. On the first page, scroll and select a row. Visit page two
   and select a different row. Return twice and check both selections
   and scroll positions against the earlier frames.
2. Check both page buttons and File menu commands at the boundaries.
   Try Command-T and repeat with the other button style. In Favorites
   neither page command should run.
3. Favorite a row. Try opening a plain text proof. Confirm the warning,
   title, selection and favorite still identify the first report.
   Use Command-J and return to Browse. The reviewed row should be visible.
4. Open a different, single-page report. Check the new title, first row
   and empty Favorites. A header-only report has no rows and no active
   favorite or page buttons.
5. Click a removed row, then use an arrow key to select an unchanged
   file. Check that the missing-file warning clears. Arrow back and check
   that the warning returns.
6. Mark more favorites than fit in the window. In the scrolled Favorites
   list remove a middle row, then the last row. Check that the next row,
   or the previous row at the end, stays highlighted and visible. Remove
   the final favorite and check that the button is disabled.

### From SheepEdit to Scout

Save a changed copy on the startup disk's Desktop. In Scout, type part of
the new name in a different folder. Click Desktop or press Command-D.
Check the scope, unchanged criteria, text preview and Command-E selection
in Finder. In Scout, cancel a folder change and rescan. The Desktop scope
should remain. Choose a different folder and verify that the label and
results change together. Check the saved bytes after shutdown.

### Scout palettes and saved searches

1. Use a private folder with a TEXT file, an application, a resource-only
   file and an empty file. Search a common name fragment. Check the
   channel counts. Close and reopen Preview after scrolling. The list
   position, selection and typing focus should stay put.
2. Select Resources, require both forks, save and repeat. Check that the
   duplicate takes no extra slot. Change every criterion and click the
   saved row. Check the restored controls, matching files and export.
3. Relaunch, show Saved Searches and apply the same search again. Switch
   folders and confirm that applying it rescans the chosen folder. Remove
   a test search and verify unrelated searches and documents survive.
4. Check the query, selection and Show in Finder button with both palettes
   open on the smallest desktop. Repeat on a wider desktop and another
   appearance. Test unavailable Preferences separately.

### SheepShell command recall

1. Type a draft. Click a Folder pipeline and verify only its command
   reaches the input. Check that the transcript is unchanged. Down must
   restore the draft. List Forks executes immediately and retains it.
2. Open History. Recall a command, restore the draft and repeat with a
   different Commands category. Cancel a long scan with Escape. Recall
   and run it to completion. With at least seven entries check Older
   and Newer and the disabled button at each end.
3. Save a selected row and the transcript with History open. Compare
   both with known input. Search, copy and paste on dark paper. The row
   number should identify the selection even with a black highlight.
4. Relaunch on a wider desktop. Confirm the palettes remember visibility
   while the command history starts empty. Check that the prompt and Stop
   are reachable with both palettes open at 640 by 480.
5. With a nonempty transcript, use Command-K in Command Guide and File >
   History Sheet. Escape must restore the transcript both times. Check
   Command-K still clears visible output. The floating History palette
   leaves the worksheet active and is a different test.

### SheepFetch palette restoration

For a repeatable run in either appearance, [check a sequence of guest captures](fetch-guest.md).
Run the independent checks below offline in Platinum and Onyx. For each row,
restore a disposable guest with no SheepFetch preferences. Quit SheepFetch
before changing resolution.
Use the Window menu to show or hide palettes. Record the visible windows,
their bounds and the menu labels. Check that Stop stays in view.

| Action | Expected result |
| --- | --- |
| Launch at 640 × 480. Quit without touching the palettes and launch at 1024 × 768. | Transfer Info starts closed, leaving Status and the instructions visible. On the wide desktop it opens beside the queue. Rate Meter stays closed. |
| At 640 × 480 show Transfer Info with Command-J and relaunch. | It reopens even though it overlaps the queue. |
| At 640 × 480 show Transfer Info, close it with the close box and relaunch at 1024 × 768. | It stays closed even though it would fit. |
| At 1024 × 768 drag Transfer Info down near the bottom-right corner and record its bounds. Relaunch there, then at 640 × 480. | It first returns to the saved position, then opens at the small desktop default with a reachable title bar. |
| At 640 × 480 put a disposable plain text file named `SheepFetch Transfer Prefs` in the guest Preferences folder before launch. Show Transfer Info and relaunch. | The window works for the session. It starts closed again and the unrelated file remains intact. |
| At 640 × 480 show Transfer Info, show and hide Rate Meter and switch to Finder and back. | Transfer Info returns above the queue. Rate Meter stays hidden. |

The [host test](../tests/palette_layout.c) checks preference fields,
visibility and bounds. Check [SheepFetch defaults](../apps/SheepFetch/Views.h),
preference file handling and window stacking in the guest.

### Selection and destination changes

- In a private ScriptDeck build fail selection once after creating
  ViewCheck, with Rehearsal already run. Supply SheepMonitor and
  SheepCommander for dictionary lookup. Check the button and Command-R
  cannot add a second result. Choose ViewCheck again to enable Run.
- Verify a SheepFetch download in the default folder. Move Downloads
  aside in Finder and transfer another item. The old result and digest
  should clear. Next should offer the earlier item again.
- Send a status query with an inspector in front. Check cursor recovery
  once the app is idle. Repeat with another process in front and verify
  the receiver leaves that process's cursor alone.

### Managed batch recovery

On disposable media, rename Monitor 2.shp temporarily and check from
Sheep Update. Expect Monitor 1 checked, Monitor 2 stopped and later files
skipped. Change pages and confirm the lower box still names the missing
file. Restore it. Cancel a check and confirm that no installation is
reported. Select five nonadjacent applications across the four pages.
Open and close release notes, install and press Escape during transfer.

Record the actual number completed. After Check Again, compare Installed
with those names. Select the remaining offers and finish. If there are
no further offers, page through the final batch and try Command-I with
Install disabled. Reopen SheepPkg and compare My Applications with both
batches together. Verify receipts and both forks after normal shutdown.

### TimeCapsule restore preview

Use a fresh private Vault. Install 1, stage 2, quit, reopen and recover.
Select release 2 and inspect entry 001. Check that the release selection
and current entry stay at 2. Open Preview. The source now shows version
1, with entry 003 as the proposed destination. Try changing selection
and installing while preview is open. Escape should leave two entries
and restore the previous release selection.

Preview again and restore. Verify the new receipt and both forks against
entry 001. Keep entry 002 intact. Generate six entries, inspect the oldest
page, preview 001, and temporarily rename Monitor 1.shp in Finder before
confirming. Check for refusal with six entries, then restore the file,
repeat the preview and verify entry 007. Check both the compact and
side-by-side inspector positions.

## QuickDraw edges

Run this after changing offscreen drawing or clipping. [EdgeTest](../tests/EdgeTest.c)
is a private PowerPC probe outside the shipping suite. From the Apps root
with the [build prerequisites](../README.md#build-and-test), use a fresh output directory.

```sh
make edge-test
```

Portable suite CI runs this build and MacBinary inspection. The following
visual checks require a guest and remain manual.

Check for creator `EdT1` and both fork digests. Transfer the intact MacBinary
to an owned disposable Mac OS 9.2.2 guest and decode it there, or use a
fork-preserving read-only test disc. Keep captures local.

1. Open at 640 × 480. Confirm **Buffered**. **Direct (fallback)** means the
   buffer was unavailable and the buffered check remains unmeasured.
2. Start at the upper left. Press **Command-N** three times to visit the
   other corners clockwise. At each stop wait for the white square to arrive.
   Check that all 16 × 16 pixels are visible, the previous mark has cleared
   and the four coloured strips reach the field edges. Save each state.
3. Choose **Draw Directly** (Command-D). Confirm **Direct** and repeat all
   four corners. Compare matching 320 × 176 field crops at content offset
   (24, 48) within the same theme and depth. Expect identical pixels with
   the pointer outside. This exercises the fallback renderer without forcing
   allocation failure.
4. Cover and expose the field. Check the same corner again, switch back to
   buffered drawing and quit. Record the OS, theme, depth and any differences.
   See the [coordinate example](classic-practice.md#check-all-four-edges-of-an-inset-drawing).

## NativePhoto standalone editor

Use the [standalone build and guest instructions](native-photo.md).
Record input hashes before launch. Test on a compact desktop with no
network or helper. Use a 1200 × 720 24-bit photo and a matching V5 alpha
layer. Repeat with an odd-width image to exercise row padding.

1. Cancel Open, then open the photo. Check color order and orientation.
   Reject a wrong-size layer and confirm the current photo is unchanged.
2. Add the alpha layer. Set brightness to +10 and opacity to 90%.
   Toggle Grayscale. Undo, redo and undo again. Toggle Original and save
   a new copy. Compare all output pixels with a full-size reference.
3. Try opening a truncated BMP. Confirm the previous edit still displays.
   Reopen the saved image. The fitted view should match the edited preview.
4. Make a change and cancel quitting. Try replacing the saved copy.
   Check its hash, undo the edit and quit. Verify original hashes.
5. Repeat with a JPEG and transparent PNG on 640 × 480 and 800 × 600
   desktops. Raise brightness, contrast and saturation by ten and lower
   opacity to 90%. Compare the exports across desktops. Check the wider
   histogram against the preview pixels, excluding the margins.
6. Compare PNG and BMP pixels for the opaque composite. Measure JPEG
   error against PNG. Rotate and flip a square crop and check its saved
   pixels. Reopen a transparent PNG alone and verify an unedited PNG
   export preserves RGBA. Reject a damaged PNG without losing the edit.
