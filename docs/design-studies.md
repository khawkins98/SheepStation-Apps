# Window studies from the application family

These notes describe private prototypes and the questions behind them. They include proposed behavior and observations from different builds. Use the [design system](application-design.md) for current guidance and the [family guide](family.md) for available commands. A trial does not establish support in a release.

## What the SheepDisk trials showed

At 640 × 480, a short strip below the list kept both fork counts visible without covering names. A detached inspector at that size covered columns. We accepted that overlap to keep one inspector at all sizes. Check that dragging it reveals the obscured values.

At 800 × 600, the floating prototype made space by narrowing the document. At 1024 × 768 the list and the larger inspector could sit alongside one another. A detachable prototype kept the wider document and opened its palette over part of it. Check the actual rectangles, including borders, before choosing a default. A display resolution alone does not guarantee a fit.

A menu can say Hide Inspector even when a document obscures it. Test for readable content after showing, dragging, switching applications and returning. In the first floating trial, creating the utility window before showing the document left it hidden at the smallest size. A later build changed initialization order and explicitly brought the window forward. The combination worked on the next trial. We did not isolate the effect of either change.

Two checks failed in the initial floating prototype. After a round trip through Finder, the document could obscure part of the moved palette. Reducing the display from 1024 × 768 to 640 × 480 with the app running left the document partly outside the screen. Relaunching fitted the main window again. Treat activation and live display changes as separate tests from restoring saved coordinates.

In the revised SheepDisk trial on SheepStation with Mac OS 9.2.2, bringing the visible inspector forward on document activation kept a moved palette above the list after returning from Finder at 640 × 480 and 1024 × 768. On both Platinum and Onyx, closing its box at 640 × 480 and relaunching at 800 × 600 left it closed. Command-J restored it beside the document. Relaunching at 1024 × 768 kept it open. These checks cover one palette and resolution changes between launches. Live resizing remains open.

## What the SheepFetch trial added

Test the worst placement with two views open. At 640 × 480 the first inspector covered Stop. Moving the document up, placing the inspector below both command rows and putting a shorter meter under the queue kept those commands reachable. Some columns still required moving a palette. At 1024 × 768 both views fit beside the document. On Platinum and Onyx a moved meter remained visible after closing the inspector and relaunching.

Give each window a clear owner for its numbers. Transfer Info followed one row. Rate Meter counted incoming bytes across attempts, including bytes later rejected, and excluded local verification. A separate test build paused an import after one MiB. The meter showed zero and explained the wait while the inspector kept the byte count. Escape and Retry still worked. A stalled operation is a useful time to test both the information and the controls.

## Keep the selection when the list moves

In SheepMonitor the selected process moved from last to second after sorting.
Both inspectors followed it by process serial number. When it quit, both
views cleared. The next process needs its own history even if it has the
same name. Show the unit and interval the system actually supplies. A
change in active ticks alone cannot establish CPU utilization.

With every utility window open, click a new row once and operate a native
button. Repeat with the keyboard. In the first trial shortcuts worked while
the window layer swallowed document clicks. The revised shared handler
recognized the application's own palettes and kept the document as their
command target. Repeat this check after switching through Finder.

## Let the content give the player its character

WaveDeck keeps native transport buttons and gives the waveform, time display
and peak bars their own colors. The controller works with the playlist and
meters closed. A playlist click changes tracks, and Previous and Next provide
the same path in the main window. Auditioning a selection stops at its end
even when the user has asked to play whole tracks in sequence.

Set the text color again after painting a custom bar. In the first build
the last dark meter segment also colored the percentages. Test a quiet
passage as well as a loud one. Validate sound separately from the animated
meter. WaveDeck can show the right source peaks while the output has gaps.

## Show exactly what typing will replace

In SheepEdit, Find can sit in front while the document owns the keyboard.
Give only one text field the caret. After Return, show the selected source
text even when the palette is still in front. Try typing one character,
cancel Save a Copy, then Undo. Check the original selection and the text
together. Repeat after hiding Find while typing a query.

Try moving Find & Line over the match on a 640 × 480 desktop. The footer
still reports six selected characters on line 31. Can you tell which
word typing would replace?

![SheepEdit with the floating Find and Line window covering the match on line 31](https://media.allaboutken.com/n/sheepstation/apps/sheepedit-covered.png)

Press Command-J for Show Selection. SheepEdit scrolls the document until
the selected word is visible above the palette. The selection stays on
line 31.

![The word needle highlighted above the unmoved Find and Line window](https://media.allaboutken.com/n/sheepstation/apps/sheepedit-revealed.png)

A correct line number and byte count missed two failures on both Platinum
and Onyx. Updating button titles during every palette paint left the source
partly blank. Move control changes to the code that changes the query or
mode. Then a front palette made the selection invisible even though typing
replaced it. Track application activity across the document and its own
palettes, and decide separately which editor receives the keystroke.

## Keep the two sides of a comparison steady

SheepCommander keeps the left folder on the left when Tab makes it the
destination. Swap the From and To labels and follow the selected name
across the lists. Row numbers can differ. The other pane's cursor may
point at an unrelated file.

Give each fork its own scale and compare the two files across a row.
Equal bars can hide a one-byte difference. Label what was checked, and
leave later checks marked unchecked if an earlier one stopped the work.
Distinguish a missing file from an empty fork.

Close the inspector and try the same action. Direction, refusals and the
outcome still belong in the working window. A name conflict should stay
visible when you return to that row, until the folder contents are read
again. A second attempt must never silently replace the existing file.

## Explain what the numbers describe

SheepArchive lists a parcel with zero resource bytes. Its File Information
palette can show 2,934 resource bytes for the enclosed application at the
same time. Label the folder columns and the inspector so the reader knows
which object each describes. Keep the disk measurements stable across a
verification.

Distinguish a written checksum, a successful read-back and a failed check.
When the main window says a check failed, reopen the inspector. It should
explain the failure and withhold the damaged contents. An invitation to
verify an unchecked file would contradict the result. Change the selection
and check that the warning stays behind.

## Separate a search from its results

Scout saves the criteria that produced the list. Export writes the matches
visible at that point. Give the two commands distinct names. State the
scope beside the saved searches so the user knows which folder will be
read. On recall, update the field, channel, checkbox and counts together.

Test both palettes at once. Scout's first compact layout covered the names
and part of Show in Finder. Shortening Preview and moving Saved Searches
over secondary columns kept the names and primary action accessible.
Close Preview and check the scroll origin and selection. Cache the sample
on selection changes and keep file reads out of the paint callback.

## Let people try a command without losing their place

SheepShell's Commands and History palettes put a line into the prompt.
Return runs it. Down brings back the draft that was there before the
first recall. Browsing several examples in succession must preserve
that same draft. A toolbar command that runs immediately should leave
the draft alone too.

Keep examples and history out of the finite transcript while browsing.
Save the log with History open and compare it with a known session.
Check both focus and content by copying a selected row, pasting it into
the prompt and confirming that nothing ran. On a dark worksheet mark
selected line numbers independently of the system highlight.

Keep history in memory unless someone explicitly requests persistence.
On relaunch it makes sense to restore an open History window with no
commands in it. A saved transcript can still contain private paths.

## Name the target of each action

In ScriptDeck, someone can select Answer, review a previous rehearsal
and look up a SheepDisk command at the same time. Run uses Answer.
Save Result and Copy Result use the numbered rehearsal. Copy Name
takes the selected dictionary verb. Keep these selections independent
and show the target next to the action it governs.

At 640 × 480, a floating dictionary hid part of the selected name and
Copy Result. Showing four commands per page instead of six left both
visible. Try the overlap with real data before adding another view.
Check that a failed lookup clears the old commands and leaves the
script and its reports alone.

Test copying by pasting into another application after quitting the
sender. Check every retained byte against an export, including text on
other pages. If the result was shortened, tell the user how much was
kept before they rely on the copy.

## Keep the evidence of a batch on screen

A progress bar can reach the end of one package while eleven others
remain. Name the unit for each indicator. Sheep Update gives the bar to
the current file and the count to the whole job. Count an installation
only after its receipt and files have been committed.

Keep checking separate from installing. Stopping a check changes no
applications. Stopping an install can leave earlier work in place. Show
which item stopped, what finished and what was skipped. Leave this
information available until the user decides to move on. A scheduled
refresh should wait while someone is reading a failure.

Try a batch larger than the visible list, with gaps in the selection.
After cancelling, page back to the earliest completed item. Verify it
independently in Installed. After retrying, distinguish the last batch
from everything installed over several runs.

## Keep a live instruction independent of the next edit

A stage operator can be listening to cue 1, editing cue 2 and looking
for a replacement file for cue 3. Give each action a clear target. In
CueSheet the running order marks Live and Armed separately. The note
editor belongs to Armed. The monitor follows Live until playback ends,
then returns to Armed. Selecting a row never starts playback.

A useful monitor answers a question the document cannot keep in view.
Here it preserves the current stage direction while the operator types
the next one. Make the time source clear. A countdown based on guest
ticks estimates remaining clip time. It cannot tell when a speaker
will fall silent.

Repeat the same cue with the monitor open and closed. Compare captured
audio across those runs and separately against the source. Two matching
outputs can share the same playback error. Test a streamed clip too,
since drawing and refilling buffers share the application event loop.

## Make the preview agree with the action

In a version browser, selecting an older entry should leave the current
installation alone. Show both entry numbers. When a restore preview
takes over, highlight the actual source and name the proposed destination.
Cancel should bring back the previous selection. Avoid putting a second
write command under the pointer when the confirmation button disappears.

Keep receipt information distinct from a fresh file check. Two versions
of SheepMonitor in the practice Vault have identical data and resource
fork lengths. Their contents differ in both forks. A version label and
a byte count cannot identify the copy the user reviewed.

Test the time between preview and confirmation. Move a required file
aside in Finder on a disposable disk, then return to the application.
Check that the operation stops, the earlier copies survive and a new
preview works after the file returns.

## Keep the evidence when the view changes

In the PressCheck and PressView study, try collecting two files named Proof in Favorites. In their original folders
the names made sense. In one list the rows can look identical, right down
to the byte counts. Show the relative paths where the files come together.
Keep the selected path visible and use it to identify the row across pages.

A missing file deserves a selectable row. Leave its current size blank.
Zero means the file exists and the fork is empty. Put the earlier values
in a clearly marked baseline column or inspector. When the user accepts
the current scan, drop missing rows and clear any selection that depended
on them.

Give the scanning tool and report reader the same shortcut and the same
definition of what needs review. Try stepping across a page boundary
and back to the beginning. Make the destination visible on each step.
The report describes a past scan. Opening one cannot establish that the
files are still there or that a document will print correctly.
