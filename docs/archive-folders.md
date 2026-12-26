# Pack and restore a folder with SheepArchive

Use the File menu to move a folder with its subfolders, empty folders and
both file forks. Keep the original until you have compared the restored
copy. For a single file, use [Pack and Verify](archive-recovery.md).

## Make a copy to carry

1. Close files in the folder. Choose **Source** and select the whole
   folder, for example **Notes**. The main list shows only loose files.
   Packing a folder includes subfolders and hidden items too.
2. Choose **Target** and pick a writable folder outside the source and
   outside Installed. SheepArchive remembers this choice until you quit.
3. Choose **File > Pack Folder** (Command-B). Look for **Notes Packed**
   in the target. For a long name SheepArchive uses the first 24 bytes
   before adding the suffix.
4. Keep **Folder Index** and every numbered `.shp` together. Copy the
   entire packed folder. Gaps in the numbers represent folders.

## Check the copy before restoring

1. Choose **Source** and select **Notes Packed**. Choose **File > Inspect
   Folder** (Command-I). The app checks the index and reads each parcel
   without writing. Only restore archives from a trusted source. A valid
   checksum cannot tell you who created them.
2. Review the list. Row 1 names the root folder. A **Parent** of 1 means
   the item belongs directly inside that folder. Use the scroll bar or
   arrow keys to see more. Command-U returns to the ordinary file list.
3. Choose **Target** and select a writable folder with room for a new
   **Notes** folder. Choose **File > Restore Folder** (Command-E).
   SheepArchive checks each file again. It keeps existing names intact.
4. Open **Notes** in the Finder. Compare a file with both forks against
   the original using [SheepCommander](family.md#sheepcommander).
   Folder dates and Finder layout are not preserved.

## If the operation stops

- **Name in use**. Pick a different target. Inspect the packed folder
  again before retrying a restore.
- **Missing or damaged parts**. Copy the entire packed folder again to a
  fresh destination. Leave unrelated files out of the packed folder.
- **Stopped or disk full**. Look in the target for the named **Incomplete**
  folder. It can contain partial work. Confirm it belongs to this attempt
  before moving it to the Trash. Free space, then start over.
- **Too large or invalid name**. Split the source into smaller folders.
  Allow 128 entries including the root and 16 levels below it. Each
  file plus its 128-byte parcel overhead must fit in 2,147,483,647 bytes.
  Use names of 1 to 31 bytes without control characters, slash or colon.
  Avoid `.` and `..` as names.
