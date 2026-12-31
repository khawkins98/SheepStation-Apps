# Find a large file and open its folder in SheepCommander

Use SheepDisk to choose where to look, Scout to narrow the results and
SheepCommander to compare a file with another folder. You can try the
whole trip on a copy of the standard suite without copying or moving a file.

## Start with the map

1. Open SheepDisk and wait for the scan to finish. Select Cues. Choose
   **File > Open Folder** or press Return to see the three WAV files.
2. Press Command-U to return to the parent. Cues stays selected.
3. Choose **File > Search in Scout** (Command-Y). Scout opens the selected
   folder. With a file selected, SheepDisk sends its containing folder.
   A saved snapshot needs its original volume online. If the folder
   changed while Scout opened, rescan in SheepDisk and select it again.
   Keep the two apps from the same suite together.

## Narrow the results

In Scout, press Command-0 to clear any earlier filters. Type `.wav` in
the name field and press Command-L twice. Check the line under the folder
name for **1 MiB+**. The three supplied recordings should still appear.
Select Bell.wav. **Window > Preview** (Command-P) shows the sample rate,
bit depth and channel count for a PCM WAV with a leading format chunk
and Finder type WAVE. This reads the header without playing the file.

Use the File menu to change the search. The menu shows the next choice.
The window shows the current settings.

| Command | What it changes |
| --- | --- |
| Command-U | Include subfolders or return to this folder alone. Try including subfolders from Applications to find the same recordings. |
| Command-L | Cycle through minimum total sizes of 100 KiB, 1 MiB and 10 MiB, then any size. Both forks count. |
| Command-T | Cycle through files modified in the past 24 hours, 7 days or 30 days, then any date. Use Rescan to update the time window. |
| Command-0 | Clear the name, size, date, channel, both-forks requirement and subfolder setting. Keep the current folder. |

The [saved searches](family.md#scout) include these filters. A time
window moves with the guest clock. Files with unknown or future dates
are excluded when the date filter is active.

A scan visits at most 256 catalog entries, including folders, starting
with the current folder. Filtering the results does not extend the scan.
If Scout reports a partial scan, choose a smaller folder. Scout skips
alias targets. Select a nested match to see its containing path or
export the results with Command-S to compare full relative paths.

## Continue in SheepCommander

With Bell.wav selected in Scout, choose **Show in SheepCommander**
(Command-G). Check that Cues is the left folder and Bell.wav is selected.
Use Command-R to choose the right folder for [comparison](commander-compare.md).
The handoff does not start a copy.

If the file moved, rescan in Scout. If the companion app is missing or
busy, use Command-E to reveal the selection in Finder and choose the
folder in SheepCommander when ready.
