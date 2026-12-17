# Disk investigations

Install the [suite](../README.md) in one writable folder. Keep SheepDisk next to SheepShell. Use a disposable folder for the first investigation and keep saved snapshots and exports outside the measured tree.

## From terminal to map

1. Drag a Finder folder into SheepShell or type `du -h` followed by a quoted classic path. Wait for Complete. Escape stops a scan.
2. Enter `map` or press Command-I. SheepShell sends the last complete folder measurement, including both forks, to its sibling SheepDisk via a local Apple Event. It launches that copy if necessary. The map shows **From SheepShell**. A failed transfer leaves the shell report available.
3. In SheepDisk, click a tile to select it. Click a selected folder again or press Return to descend. The last three path components are clickable. Backspace or Command-U moves to the parent. Type a prefix and use Tab to cycle matches, including files too small for a visible tile. Arrows step through children. Control-click a tile for its action menu.
4. Command-F cycles both forks, data only and resources only. Command-T toggles ordering by size or name. Command-E asks Finder to reveal the selected item after checking its catalog identity. Command-R takes a fresh measurement.

## Before and after

- **Save** (Command-B) writes a complete, whole-root snapshot and pins it as the baseline. Saving while drilled down still records the entire investigation. Give each snapshot a fresh name.
- Change a file in the test folder. Command-R rescans and compares with the pinned baseline. **Open** (Command-L) loads a saved snapshot for browsing and pins it for a later rescan. If the original volume cannot be identified, the saved tree remains browsable offline.
- **Compare** (Command-K) reads an older snapshot against the current complete map. Use the same volume and folder. The older file is always the left side of the comparison. A negative delta means fewer bytes in the current measurement.
- **Map / List** (Command-G) switches between the map and changes. Up and Down move one row, Left and Right move a page, Return locates a surviving item in the map. A removed item has no live location. Command-S exports the current view as tab-delimited text. Folder rows include descendants, so summing the change rows can double-count bytes.

## Script a comparison

Start SheepDisk first. Command-I in ScriptDeck creates Investigation.scpt in Documents:ScriptDeck. Choose it and press Command-R. It asks for the folder and the saved baseline, returns the scan and change summaries, and reveals the largest file in Finder. The [example source](../apps/ScriptDeck/ScriptDeck.c) uses these dictionary terms.

```applescript
set targetFolder to choose folder
set oldFile to choose file
tell application "SheepDisk"
    set scanText to scan tree targetFolder
    set changeText to compare baseline oldFile
    set bigName to reveal biggest
end tell
return {scanText, changeText, bigName}
```

The existing SheepShell folder report and tree report remain separate operations. Interactive scans yield after up to 32 catalog calls. The original scan tree command is synchronous and can take longer on a slow volume. For cancellable scans and Script Editor recording, see [recordable SheepDisk](recordable-disk.md).

## What changes mean

The [snapshot format](../kit/SheepKit/Snapshot.h) records directory relationships, catalog IDs, names, file modification times and logical fork lengths. It stores no file contents. A SHA-256 trailer checks the snapshot bytes for accidental corruption. Keep snapshots private because they contain names and paths.

Comparisons require matching volume name and creation time, root directory ID and creation time. Catalog IDs pair items within that root. Renames and moves are reported on the affected entry. A moved folder does not report every unchanged descendant as moved. Timestamp-only file changes are marked Modified. Equal-size edits with identical modification timestamps, changes to Finder metadata alone and re-use of catalog IDs may escape detection. Volume clones can share identity. This is a space investigation, not a backup or content-integrity check.

The scan budget is 32,767 entries plus the root and 64 directory frames. Signed Classic catalog lengths that appear saturated are unknown. Partial and cancelled measurements cannot be saved as complete snapshots. The maximum change export allocation is 8 MiB. The preferred application partitions are 24 MiB for SheepShell and 28 MiB for SheepDisk. Use sufficient free contiguous guest memory to run them together.

## Repeat the guest checks

1. Run `make test suite`, then `python3 tests/usage-media.py --large`. Record the digest and expected totals printed by the tool. Use build/Investigation.dsk only for testing. Use `--large --over-depth` for the separate 66-level depth test. The regular large fixture keeps the second folder within the traversal bound so the startup disk can be scanned completely.
2. On separate writable guest clones, copy the three folders to an empty desktop and eject the disc. Use the same input image under Platinum and Onyx with no Unix volume or network. Open Get Info on Survey, then drag it into SheepShell and run `map`. Check the **From SheepShell** status. Compare the parenthesized logical byte count, not the allocated size.
3. Save a snapshot outside Survey. Control-click Level 0 and open it. Type Level, press Return, click the Survey breadcrumb and toggle the sort order. Reopen the snapshot and rescan. Require zero changes.
4. In Finder duplicate only the disposable Swatches file in Survey. Rescan. Require one addition, six extra data bytes and 131,072 extra resource bytes. Export changes and locate the new item. Run the ScriptDeck investigation against Survey and the same snapshot. Require a matching summary and Finder selection.
5. Attempt to open Tools:Invalid. Keep the prior tree intact on failure. Choose the guest startup disk and try comparing it with the Survey snapshot. Reject the mismatched root. Scan the volume with SheepShell and transfer it with `map`. Compare the received tree to its originating scan, since normal activity between separate scans can change system files.

The [host tests](../tests/snapshot.c) exercise corruption, every truncation of a small snapshot, invalid parent references, duplicate identifiers, different roots, incomplete inputs, renames, additions, removals, resource-only growth and the full node budget. Keep the [SheepDisk dictionary generator](../tools/record_dictionary.py) synchronized with the public Apple Event handlers.

## Phase B2 results

15 December 2026. Development stayed on feature/disk-investigations. No release, host integration or physical Mac test.

| Build or evidence | Identity |
| --- | --- |
| First feature revision | `35d826db5205d3b7b45a098c3d0750bc11d3f0c3` |
| Finder error fix | `1ebe319f05cdc1ee36256720e8e18107cdc83b23` |
| Final default manifest SHA-256 | `452ff6564bc5031c3f665935213f175a487e9831ab5b9017207988aad9c09bd8` |
| Final default disc SHA-256 | `551c90b5a9ac4ba34ea3a709ebf6a46d85b11f560beed41dfa7354c313244d0c` |
| Final extended manifest SHA-256 | `a15e481f7bb0ee20942bdb2af0eb90678b1df1e0c5a94c1fb907ec194f88b7ec` |
| Final extended disc SHA-256 | `f1c8965e1d59efa428b82df1803f5cf9263fc6785c571916164d435a2da58efc` |

Two clean builds of the fixed revision reproduced both forks and Finder metadata of the 14 default apps, generated WAVs, Monitor package files and disc partition headers. The optional build added PressView. Both distributions passed negative inventory and integrity tests. Host address and undefined behavior sanitizers passed the scanner and snapshot tests. Guest workflows used the three tools on diagnostic media. This run did not exercise the entire family.

The first development build stopped at 16,383 entries on a populated disk and correctly refused a partial snapshot. A separate 66-level tree also reported partial. After increasing capacity, the normal large test used the 34-level companion folder. Only the test folders were edited. The full-volume scans ran against independent, writable Mac OS 9.2.2 guest clones, v02.28 ROM, 256 MiB, networking disabled and no Unix volume. The optical image was ejected before application tests.

| Observation | Platinum | Onyx |
| --- | --- | --- |
| Survey folder in Finder, SheepShell and SheepDisk | 3,088 entries, 4,927,103 logical bytes | Same |
| Save, reopen and rescan | No changes | No changes |
| Control-click, keyboard descent, path and sort | Passed | Passed |
| Duplicate Swatches and rescan | One addition, +6 data and +131,072 resource bytes | Same after retrying the Finder copy |
| Export change rows and locate the addition | Passed | Passed |
| Invalid snapshot and unrelated root | Both refused | Both refused |
| Startup disk transferred by map | 19,470 entries, 1,571,154,206 bytes | 19,569 entries, 1,581,395,301 bytes |

The startup disks differ. Each transfer matched its own originating measurement. A separate earlier Platinum scan measured 2,048 fewer bytes in the System Folder. Saving a full-volume baseline on that volume also caused the next scan to include the new snapshot and preference changes. Fixture expectations remain independent of these active-volume observations.

### Failures, fixes and retests

The initial Onyx attempt to duplicate the file acted on the desktop instead. An extra disposable folder copy remained outside Survey. The unchanged comparison correctly found no additions. After opening Survey and verifying the Finder selection, duplicating Swatches produced the expected delta. Whole-volume item counts include guest-specific fixtures.

The first Onyx script run selected Swatches but timed out confirming the selection. SheepDisk reported a missing file instead of the Finder error. A retry succeeded. The fix returns the actual error and allows five seconds per Finder request for SheepDisk. It does not automatically retry. The other applications keep their original timeout.

For both appearances we installed only the updated SheepDisk from the fresh diagnostic disc on the existing disposable setup, ejected it and reran the saved script. SheepDisk was the only application whose fork hashes changed. Both returned one addition, zero removals, zero changes and Swatches as the largest file, with 5,058,181 logical bytes in the rescanned folder. Onyx additionally detected a rename and a file moved outside the root alongside the duplicate. Platinum disabled baseline operations after cancellation and recovered the original comparison on retry.

The original and updated diagnostic discs retained SHA-256 digests `b8ee35e129811ba022bc3b6f14b304bb39fad4f926ca80b20525dcde053396ef` and `3d0f4e5e39a5bf0f58897b1d085b864caa1fa7263f437a5aa4de27987a52ccd1`. All five guest sessions shut down normally. The private Investigation gallery and logs stay outside Git. Tests do not establish reliable timing on slow disks, compatibility with physical Macs, or detection of all possible file edits.

## Browsing long comparisons

SheepDisk 4 adds Previous and Next to the changes view. They move focus to
the first change on the adjacent page. Left and Right keep the existing
keyboard shortcuts. Return locates the focused item when it still exists.
The smaller window shows six changes per page and the larger one shows ten.
The list shares SheepPkg's button geometry and Appearance colors. The page
number uses light text on the dark map. Folder selection and snapshot saving
still use the existing native dialogs, and the window keeps the SheepDisk icon.

### Finder confirmation

On Mac OS 9.2.2, Finder selected the nested SheepCommander application but
returned -1728 when SheepDisk asked it to resolve the selection in a second
Apple Event. The revised SheepDisk 4 uses Scout's single selection query.
It requests an alias and verifies volume, parent ID and filename before
bringing Finder forward. A successful Reveal request alone is insufficient.
