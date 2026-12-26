# Check files and recovery on a compact desktop

Choose the result you need to verify. Each exercise uses the standard
suite copied to a disposable Mac OS 9 desktop.

| Task | What you should see |
| --- | --- |
| [Find WaveDeck in Scout](#find-wavedeck-in-scout) | Finder selects the second search result. |
| [Inspect a sound in SheepShell](#inspect-a-sound-in-sheepshell) | The listing and file details agree on both fork sizes. |
| [Compare a copy in SheepCommander](#compare-a-copy-in-sheepcommander) | Refresh clears verification. A fresh comparison confirms the copy. |
| [Restore PressCheck in SheepArchive](#restore-presscheck-in-sheeparchive) | A second restore refuses the existing name. |
| [Recover an update in TimeCapsule](#recover-an-update-in-timecapsule) | Restoring an earlier version adds a journal entry. |

Follow the [compact guest setup](compact-guest.md#prepare-one-run) for
both Platinum and Onyx. Use the unmodified Applications folder with
its supplied subfolders. Keep the pointer outside the content, wait for
each operation to finish and save the named PNGs in a private directory
per exercise. Several exercises reuse filenames. For each command below,
set `frames` to that directory and run from the Apps root with Pillow.

## Find WaveDeck in Scout

Open Scout in Applications. Hide Preview with Command-P and leave Saved
Searches closed.

| Save as | Action and result |
| --- | --- |
| `matches.png` | Press Command-F and type `deck`. Look for ScriptDeck selected above WaveDeck. |
| `empty.png` | Press Command-2 for Documents. The list and file details should clear. |
| `apps.png` | Press Command-3 for Applications. Both results return. |
| `second.png` | Press Down. Read WaveDeck’s name and both fork sizes. |
| `verified.png` | Press Command-E. Confirm Finder selects WaveDeck. Click Scout’s title bar and check for “Selection verified in Finder.” |

Run `python3 tests/scout_guest.py "$frames"`. The checker compares the
filters, results and details inside Scout. Record the Finder selection
separately.

## Inspect a sound in SheepShell

Use a short startup disk name so the path through Applications, including
the trailing colon, fits in 65 characters. Leave History closed. Press
Return after each typed command.

| Save as | Action and result |
| --- | --- |
| `ready.png` | Launch SheepShell. Check the Commands palette is visible. |
| `closed.png` | Hide Commands with Command-/. Read the Applications path. |
| `folder.png` | Enter `cd Cues`. Check the path ends in `Cues:`. |
| `forks.png` | Enter `ls -l`. Bell, Crossfade and Curtain should each have 1,411,244 data bytes and zero resource bytes. |
| `details.png` | Enter `file Bell.wav`. Check type WAVE, creator TVOD and the same byte counts. |
| `dark.png` | Press Command-J. Read the same transcript on dark paper. |

Run `python3 tests/shell_guest.py "$frames"`. The checker compares repeated
character shapes. Read the names, types and numbers yourself.

## Compare a copy in SheepCommander

Use a fresh copy of the suite. This exercise adds CueSheet to Cues.
Hide Comparison with Command-J. On the left, press Down then Return to
enter Player. Press Tab then Return to enter Cues on the right.

| Save as | Action and result |
| --- | --- |
| `only.png` | Tab back to Player. Check CueSheet says Only and the direction reads Left to right. |
| `copied.png` | Press Command-K. Wait for Verified on both sides. |
| `reverse.png` | Press Tab and Down twice. Confirm CueSheet is selected on the right, with its partner marked on the left. |
| `sizes.png` | Press Command-U. Both sides should now say Sizes. |
| `verified.png` | Press Command-V. Check Verified returns on both sides and in the footer. |
| `comparison.png` | Show Comparison with Command-J. Check both forks say Bytes match and Finder details say Match. |

Run `python3 tests/commander_guest.py "$frames"`. Compare the displayed
lengths as well as the [comparison results](commander-compare.md).

## Restore PressCheck in SheepArchive

Open SheepArchive in the writable Applications copy. Hide File Information
with Command-J. Use only the archive you make here.

| Save as | Action and result |
| --- | --- |
| `source.png` | Check PressCheck is selected first. Note its data and resource lengths. |
| `packed.png` | Press Command-P. Check PressCheck.shp is selected below the original and says Packed. |
| `verified.png` | Press Command-V. Check Verified and the digest message. |
| `unpacked.png` | Press Command-R. Create and choose an empty desktop folder named `restored`. Wait for Restored. |
| `collision.png` | Press Command-R again. Check “Name in use. Nothing replaced.” |
| `copy.png` | Press Command-O and choose `restored` as the source. Check its only file is PressCheck with the original fork lengths. |

Run `python3 tests/archive_guest.py "$frames"`. Compare the restored file
with the original. The [archive’s own resource column](archive-recovery.md)
can read zero. Matching lengths alone cannot prove identical contents.

## Recover an update in TimeCapsule

Keep Vault beside TimeCapsule. Use the supplied practice releases of
SheepMonitor and leave Entry Info closed.

| Save as | Action and result |
| --- | --- |
| `start.png` | Open TimeCapsule. Check the journal is empty. |
| `installed.png` | Press 1 then I. Check entry 001 is current with version 1. |
| `reopen.png` | Press 2 then S. Wait for Ready. Quit normally and reopen the same copy. Check recovery still offers version 2 and entry 001 remains current. |
| `recovered.png` | Press R. Check entry 002 is current with version 2. |
| `older.png` | Press Left. Entry 001 should be highlighted while 002 stays current. |
| `preview.png` | Press Command-P. Check Restore Source shows version 1 and the preview proposes entry 003. |
| `restored.png` | Press Command-Y. Confirm 003 is current with version 1 and both earlier entries remain. |

Run `python3 tests/vault_guest.py "$frames"`. Record the quit and relaunch
yourself. The recovery screen can look identical before and after launch.
This tests [staged recovery](family.md#timecapsule). It leaves interruption
during a write untested.

## Record the result

Keep the JSON with the [run record](regression.md#per-run-record).
It identifies each PNG by SHA-256. Check the actual wording, appearance
and file identities by eye. A failed replay can indicate a covered field,
a stale capture or a changed layout. Preserve that attempt before retrying.
Include the separate open-palette pass and independent file checks in
[full regression testing](regression.md#guest-checks).
