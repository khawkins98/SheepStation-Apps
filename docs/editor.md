# Edit a text file in SheepEdit

Open a plain MacRoman text file with Command-O. Choose the save command
that matches where you want the edits to go.

| Goal | Command | What happens |
| --- | --- | --- |
| Update the current file | Command-S | Choose a destination on the first save. Later saves update that file. |
| Switch to a different file | File > Save As | Choose a name. Confirm Replace only if you intend to change the existing plain text file. |
| Keep the original | Command-D or Save a Copy | Choose an unused name. The copy becomes the current document. Even if the system offers Replace, this command refuses an existing name. |

Check the title before continuing. Use Command-1 through Command-3 to
reopen the last three files from this session. Use Open if a file moved.

## Replace a phrase throughout the file

1. Copy the replacement text to the Clipboard.
2. Press Command-F and type the phrase to find. Check the matching lines.
   The search is case sensitive. To use selected text for Find, press
   Command-E instead.
3. Choose Edit > Replace All with Clipboard (Command-R). Read the number
   of replacements at the bottom of the window. Command-Z undoes the
   whole operation before your next edit.

For one change, press Return in Find to select the next occurrence and
type over it. For scripting, save the source and press Command-T to
review it in ScriptDeck. Check the target before running it.

## Keep your edits after a failed save

If the original changed outside SheepEdit, save a copy under a fresh
name before opening the changed file. Replacement needs a plain text
file without a resource fork and a volume that supports exchanging files.
If the destination is locked, full or unavailable, try a writable folder
on another volume. Avoid editing the same file from another application
while saving.

If SheepEdit asks you to check another file starting
with `SheepEdit`, keep both. A different edit may have arrived during
the save. Save your text under a fresh name, then compare the files in
that folder before removing anything.

SheepEdit saves with classic Mac line endings. The
[document limits and navigation shortcuts](family.md#sheepedit) still
apply. A replacement exceeding 24 KiB or 900 lines leaves the document
untouched.

## Run a script and find an error

1. In a new document, type `return 6 * 7`. Save as `Answer.txt` in a
   writable folder. Keep SheepEdit and ScriptDeck in their suite locations.
2. Press Command-T. Check the file and folder in ScriptDeck. Sending the
   file only selects it. Press Command-R to compile and run it. Expect 42.
   Only run source you trust. Scripts can change files and control apps.
3. In SheepEdit remove the 7, save and send again. Run the incomplete
   expression. If AppleScript reports a source position, press Command-L
   in ScriptDeck to select that line in SheepEdit.
4. Restore the 7, save and send again. Run the corrected file. An older
   error cannot select a line in the changed text.

If no position is available, read the diagnostic and switch back to
SheepEdit. If you have changed files, reopen the matching saved source
before using Command-L. If the source changed after you sent it, selecting
its row again leaves Run disabled. Check the latest saved text in
SheepEdit, then press Command-T to send that version.
