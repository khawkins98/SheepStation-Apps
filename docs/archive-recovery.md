# Choosing a restore folder in SheepArchive

Open **Source** (Command-O) and select a folder containing a trusted
`.shp` file. Select that file and press Command-V to check the stored
digest against the header and both forks. A valid digest cannot tell
you who made the archive.

**File Information** (Command-J) follows the selection. Move it by its
title bar or close it to see the full list on small screens. The folder
columns always show the file on disk. A parcel stores its header, both
forks and the digest in one data fork. Its own resource column can read
zero even when it contains an application with a large resource fork.

After Pack, the inspector shows what was written. Verify reads the parcel
back and compares the digest. A successful check shows the enclosed file,
its two lengths and its Finder details. A mismatch hides those contents.
Obtain a fresh copy from a trusted source. Selecting another item or
refreshing clears the selection's result. The preview reserves no name.
Restore checks the streamed contents against the preview before publishing
the file. If the parcel changes during the prompt, verify it again.

**Restore** (Command-R) asks for a destination the first time, even
when a folder called Restored sits beside SheepArchive. Choose a writable
folder outside Installed, such as a folder you create under Documents.
The archive supplies the output name. A collision leaves the existing
file alone. To restore another copy, choose **Target** (Command-D) and
select a different folder.

The target lasts until you quit. Canceling the chooser leaves your
previous selection intact and starts no transfer. If a target is rejected,
choose it again or select another folder. After a successful restore,
open the destination in the Finder to inspect the file.

**Pack** (Command-P) still saves beside the selected original. For files
on read-only media or in an installed application folder, copy the file
into a writable working folder first. Preserve its resource fork when
copying. The archive stores one file with its two forks and selected
Finder metadata. It does not collect dependencies or related files.

## Recovery checks

Use disposable folders and a known two-fork file. Keep the original until
you have checked the restored data and resource forks independently.

1. Pack the file, verify the archive, press Restore and cancel. Check that
   nothing was created and the selected archive still shows its digest.
2. Select a locked volume and then a folder with a SheepPkg Receipt.
   Expect refusal in each case. Select an ordinary writable folder and
   restore. Confirm the original name, both forks and Finder type and creator.
3. Restore again. Check that no existing file changed. Rename the target
   in the Finder while SheepArchive remains open and try again. Expect
   a request to choose a target again.
4. Alter one payload byte in a disposable archive copy and select a fresh
   target. Restore must reject the digest and leave no published file.
   Check again with an intact copy. If cleanup itself fails, inspect the
   target for an incomplete temporary file.

The preflight checks the selected folder itself for an entry named
`SheepPkg Receipt`. It does not inspect ancestor folders. Keep working
files out of the entire Installed tree, including nested folders. Folder
and volume creation dates, folder ID, parent ID and leaf name help spot
changes before reuse. These checks cannot identify an exact disk clone
or prevent all changes during a transfer.

Run the host checks from the Apps repository root.

```sh
tmp=$(mktemp -d)
cc -std=c11 -Wall -Wextra -Werror tests/archive_destination.c -o "$tmp/check"
"$tmp/check"
```

These checks use simulated File Manager replies. They cover destination
selection guards and reuse, without exercising Navigation Services or HFS.
