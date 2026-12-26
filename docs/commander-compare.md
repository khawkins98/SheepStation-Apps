# Copy and compare files in SheepCommander

Select different folders with Command-L and Command-R. Select a file in
either pane. The app looks for the exact same name on the opposite side.
Tab changes the source pane. Command-V compares the selected pair.
Command-K copies a file under its original name and refuses to replace
an existing destination.

## Copy a group

Command-click individual files or Shift-click the end of a range.
Shift and the arrow keys extend a range of files. Command-A selects
the listed files in the source pane. Leave folders out of the selection.
Return opens a folder. A plain click returns to one item.

Check the selected count and transfer direction above the status line
and in the toolbar. Press Command-K. A conflict found during preflight
stops the whole group before copying begins. Deselect or rename the
conflicting file and try again. A later error or Stop leaves **completed
copies** in place. Check the count, refresh and select only the remaining
files. The app copies one file at a time, checking both forks and Finder
details before publishing each file. Refresh clears the group.

If the source changed, refresh with Command-U and select the file again.
If a folder moved or its disk changed, choose both folders again. Check
the original destination for a partial copy before retrying. SheepCommander
leaves the temporary file alone when it cannot identify that folder.

## Create a folder or rename an item

Activate the pane you want to change. Choose **File > New Folder**
(Command-N) or select one item and choose **File > Rename** (Command-M).
Type the new name in the toolbar. Press Return to commit or Escape to
cancel. Use up to 31 characters with no colon or leading or trailing
space. For a case-only change, use a unique intermediate name first.

## Read the comparison

Command-J shows or hides Comparison. The two columns always correspond
to the left and right folders. From and To swap when you switch sides.
The inspector follows the selected name, even if the other pane has a
different row selected. Move it by its title bar if it overlaps a list.

Compare the bars across one fork at a time. Each pair uses the larger
length as its scale. A zero-byte fork has a length, while a missing
file has none. Finder details compare the listed type, creator and
flags. Only Verify or a verified copy can establish a byte match.

| Result | Meaning |
| --- | --- |
| Sizes | The data and resource fork lengths match separately. The bytes are unchecked. |
| Verified | Both forks matched byte for byte. Finder type, creator and flags matched, ignoring the Finder initialization bit. |
| Data diff | The data forks differed. Resource bytes may still be unchecked. |
| Res diff | The data forks matched but the resource forks differed. |
| Info diff | Both forks matched but Finder details differed. |
| Size diff | At least one fork length differed. |
| Folder, Kind diff | Both items are folders, or only one is a folder. Contents are not scanned recursively. |
| In use | The File Manager confirmed a name conflict. Copy stays disabled for this row until either folder is read again. |
| Only, ? | No exact match was found in the opposite listing. A question mark means the listing was incomplete. |

A check describes the last comparison. Repeat it after external edits. Selection, scrolling and Tab retain the marks.
Refresh (Command-U) or opening another folder clears them. A successful
single copy rescans both panes and marks the newly checked pair. A group
copy refreshes the panes at the end. Use Verify to recheck one pair. A repeated
verification clears the old result for that pair while it runs.
The comparison covers at most 512 entries per pane. The Mac file system
can treat differently capitalized names as identical when creating a file.
Selecting a single file checks its destination name with the File
Manager before enabling Copy. A lowercase collision can change **Only**
to **In use**. Refresh after renaming an item outside SheepCommander.

The transfer engine compares data first, then resources, in 32 KiB chunks.
During Verify, a changed identity, modification time, length or Finder detail seen
between listing and completion invalidates the result. A file can still
change during cooperative execution without an observable catalog change,
for example during an edit within one timestamp tick. Stop external writers
and repeat verification before relying on a check. Dates, icon positions and
extended Finder information are outside the Verified claim.

## Regression recipe

Use disposable Left and Right folders beside the application. In Left
place a small application called Editor with both forks. Give both folders
an Index text file of three bytes, one containing abc and the other xyz.
Use Notes files of different lengths and identical Take 01 files. Include
a second pair of applications with matching data, Finder details and fork
lengths, changing one resource byte on just one side.

1. Copy Editor from Left with Command-K. Expect Verified. Copy again to
   confirm the duplicate is refused.
2. Select Index. Sizes must become Data diff after Command-V. Notes should
   show Size diff immediately.
3. Verify Take 01 and then the changed application pair. Expect Verified
   and Res diff respectively. Tab and scroll to check both panes.
4. Refresh. Equal-length pairs must return to Sizes. Choose the same
   folder in both panes and verify that Command-V refuses a self-comparison.

For a group check, use a separate fresh trial. Put Alpha, Bravo and
Charlie in Left and a different file named alpha in Right. Select Alpha
and check that Copy is dimmed. Press Command-A then Command-K and confirm
that no files are copied. Activate Right, rename alpha to Preserved,
then switch back to Left and repeat the group copy. Check that Right
contains all three copies and the unchanged Preserved file. Create a
folder, then try renaming it to Bravo. Check the message, cancel with
Escape and confirm both items still have their original names.

On a fresh pair of folders, select two files and Command-click one to
leave a single selection. In Finder, move the remaining file aside and
put another file under its old name. Return to SheepCommander and press
Command-K. Check for a source warning and an empty destination. Refresh,
then rename the destination folder in Finder. Copy should ask you to
choose the folders again before it writes anything.

For the host comparison checks, run from the Apps checkout.

```sh
out=$(mktemp -d)
cc -std=c11 -Wall -Wextra -Werror tests/commander_compare.c -o "$out/check"
"$out/check"
```
