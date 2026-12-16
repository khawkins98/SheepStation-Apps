# Moving a CueSheet show

Keep the original score and WAV files together until you have rehearsed the new copy.
A cue list stores path names and notes. It contains no recording or audio fingerprint.

1. Open a trusted cue list. CueSheet checks each WAV header and selects the first
   unavailable cue. Use **File > Check WAV Links** (Command-K) after reconnecting a
   volume or moving files in the Finder. Checking leaves the score unchanged.
2. Choose **File > Find Missing WAVs…** (Command-R) and select the folder with the
   relocated clips. Cancel leaves all paths alone. Only direct children are considered.
3. Review any rows marked **Offline**. Select one and press Command-L to locate its
   WAV individually. Use this for renamed clips, duplicate names from different
   source folders, or a recording you want to replace even though it still opens.
4. Audition each repaired cue with Command-G. Escape stops playback. A matching
   filename and supported PCM header cannot establish that the take is correct.
   The player may also encounter a read or Sound Manager failure during playback.
5. Press Command-S to save a new linked copy under a fresh name. Reopen the copy
   and check its cues. Keep the referenced files available.

Folder recovery only changes links whose current WAV failed the check. It looks up
each original filename in the chosen folder using the Classic File Manager.
When different original paths would point to a single file number in that folder,
the affected cues stay unresolved. Repeated cues using an identical original path
can be repaired together. Notes, running order and the original file on disk stay
intact. A partial recovery keeps successful changes in memory until you save or
discard them. Filename matching cannot infer the old folder hierarchy.

## Format and limits

Scores use MacRoman text with one path, a tab and a stage note per row. The
bundled `::Cues:` paths still resolve relative to the application folder. Repaired
links use absolute HFS paths, so moving the WAVs again may require another repair.
The app accepts up to 24 rows and 255 bytes per field. Folder recovery checks
leaf names of at most 31 bytes. Unsupported WAV headers and unrepresentable
replacement paths remain for manual review. Stop playback before checking links.

## Repeat the checks

From the repository root, on the host:

```sh
out=$(mktemp -d)
cc -std=c11 -Wall -Wextra -Werror tests/cue_links.c -o "$out/cue_links"
"$out/cue_links"
```

On an isolated 9.2.2 guest, prepare a disposable list that points at a missing
folder. Include two references to one valid name with different notes, a renamed
clip, a damaged WAV and a valid link that still resolves. Check the cancellation
path first. Match the folder and verify that the two references change together,
the working link stays untouched and the damaged or renamed clips stay offline.
Use Command-L to pick a replacement and compare the saved copy with the original.
Include a second pair of same-name files from different original paths to exercise
the collision guard. Run both compact and large windows when checking the layout.
