# Building for the classic Mac

Read the [Mac OS 9 design principles](mac-os-9-design.md) for the behaviors
people expect from a classic Macintosh application.

Use this page when a feature works once and you want to know what might break.
Start a new utility with [SheepCount](first-app.md). For build selection and
release evidence, use [Start here](start-here.md).

## Design the window before drawing it

Start with one task a person can finish without knowing a shortcut. Walk
through the first launch, success, cancellation and recovery. Which command
is the user expecting? Which control owns the next keystroke? What can the
user still undo? Test those answers with the keyboard as well as the mouse.

For a custom view, sketch two ways to arrange the same task before choosing
one. For example, try the status beside the action and then above the content.
Compare both at 640 × 480 with the longest message and a different theme.
Keep the version that leaves the next action clear and the content visible.
When asking someone else for alternatives, specify what should vary. In
our toy trials, the artwork changed across briefs,
but several authors still chose similar layouts. Ask for one version that
favors the largest possible work area and one that keeps every action
visible. Give both designs the same two tests. Can someone see the facts
needed for a decision together? Can they tell what the next command will
do? A useful comparison may earn its place even when the command that
acts on it belongs in a menu.

| Responsibility | Where to put it | What to avoid |
| --- | --- | --- |
| Document and selection | Keep content, dirty state, selection and undo with the app. Validate new input before replacing them. | Letting a failed open, rejected drop or cancelled dialog reset a document. |
| Commands | Share one action between menu, control and keyboard. Derive availability from the selection, focus and busy state. | Making the user click an unavailable command to learn why it cannot run. |
| Window and events | Use [LabKit](../kit/SheepKit/LabKit.c) for activation, event dispatch, native controls and invalidation. Use [document hooks](development.md#boundaries) for close decisions and cleanup. | Disposing a window while callbacks can still draw into it, or handling Quit differently from the close box. |
| Drawing | Paint from current state. Use [Appearance colors and standard controls](../kit/SheepKit/LabKit.h) for the interface. Use custom drawing for content such as the [Monitor chart](../apps/SheepMonitor/Monitor.c). | Drawing a fake system button, or pairing a fixed foreground with an unpredictable themed background. |

### Decide which tools stay visible

For a professional Mac OS 9 application, sketch the fully equipped window first.
Give frequent actions a stable location and keep the state they act on
nearby. Put occasional commands in menus. Use standard controls for the
actions and reserve custom drawing for information specific to the task.

In a private SheepEdit trial at 640 × 480, a document-first layout showed
21 full rows and brought up Find in the footer. The preferred source editor
showed 17 rows with the query, Previous and Next always visible. Marks
beside the line numbers showed where else the term occurred. Clicking a
line number selected the whole source line, even when it wrapped. Those
four rows bought a way to navigate the document while reading it.

Try the tradeoff with a real task. Find a repeated word, step forward and
back, then jump past a wrapped line. Check that the query and selection
stay understandable. If Find and Go to Line share a field, make it clear
whether Previous means the previous match or the previous line. At the
smallest window size, check that the Control Strip leaves feedback visible.

### Make the next action obvious

Consider a player that can be stopped, playing or paused. Keep the current
state in the application. Give the primary button and its File menu item
the same command ID. Use a single state value so playback cannot be both
paused and playing. Derive their titles and the availability of Stop from
that state. A timer reaching the end of playback should update the controls
just as a click on Stop would.

```c
enum { PlayPause = 1, StopPlayback };
typedef enum { Stopped, Playing, Paused } PlaybackState;

static void syncPlayback(PlaybackState state)
{
    const char *title = state == Playing ? "Pause" :
                        state == Paused ? "Resume" : "Play";
    LabTitle(PlayPause, title);
    LabEnable(StopPlayback, state != Stopped);
}
```

[LabTitle and LabEnable](../kit/SheepKit/LabKit.c) update the matching File
menu entries too. Reserve room for the longest title. Keep a custom shortcut
on the same command path. Reading the button title to decide what to do
makes a label change capable of changing behavior.

For a native checkbox, LabKit already flips its value before dispatch.
[EdgeTest](../tests/EdgeTest.c) reads `LabValue(Direct)` and redraws.
Flipping it a second time in the callback would undo the user's click.
Try the checkbox and its menu equivalent. Each should change the view once.

### Keep the selection separate from playback

A WaveDeck prototype let people drag across a waveform and play just
that passage. Keep three positions distinct. In and Out describe the
selection. The playhead shows where the listener is. Resume starts at
the playhead and ends at Out. Stop returns to In. Changing the selection
discards the old resume point. Show the bounds even while the clock moves.

Drag the same passage in both directions. Check the displayed bounds
and listen to the result. Use a clip whose beginning, middle and end
sound different. Matching recordings of a repeating tone alone can hide
a wrong start. Pause partway through, cancel Open, then resume. A clock
based on `TickCount` estimates the position. It cannot establish which
sample reached the speaker. If you capture audio, compare the same clip
in the old and new builds on the same guest. Trim silence at the edges
only. A gap in the middle is part of the result.

Check a quiet passage as well as a loud one. QuickDraw keeps the last
foreground color you set. In the prototype, painting an unlit meter
segment also dimmed the percentage drawn next to it. Set the text color
explicitly after the bar loop. Keep labels readable at zero and full scale.

### Show what is live and what is armed

In a CueSheet trial the operator could edit cue 2 while cue 1 played.
Put Live and Armed side by side above the running order. Label the note
with its cue number. Derive the preview and the effect of Go from one
rule, including Hold and the last row. Try playing cue 1, editing cue 2
and coming back to it. Then turn on Hold and check that cue 2 can be
both live and armed.

Try a rehearsal with cue 3 missing. An automatic check that selects
the first broken link silently changes what Go will do. Mark the missing
row and leave cue 1 armed at launch. An explicit Check WAV Links command
can take the operator straight to the row that needs attention.

### Keep the decision beside the files

In a two-pane utility, give the active pane a visible outline and label
the source and destination. Keep the two columns in place when Tab
reverses the direction. Move the outline and reverse the arrow. A small
mark can identify the destination file with the same name, even when it
sits on a different row. Keep that mark distinct from the selection.

A SheepCommander prototype aligned each pair of fork lengths below the
panes. Equal bars meant equal lengths. Only a byte comparison could show
“Bytes match”. Try two files with identical data and one changed resource
byte. Then change a data byte and check that a comparison which stops
there leaves the resource fork marked “Unchecked”.

Try copying `Poster` into a folder containing `poster`. An exact-name
search can miss a conflict that the File Manager catches. In our first
trial the footer reported the refusal while the main panel still suggested
Copy. Show the conflict where the user decides what to do next. Use the
same result to update the row, the guidance, the button and the command.
Switch rows and back, then change the destination. A warning belongs to
a file and a destination, never just a row number.

### Let people inspect a result without losing their place

At 640 × 480 a permanent inspector in a Scout prototype cut off the same
filename in both the list and the detail pane. Keep the name column wide.
When someone chooses Show Preview, trade secondary columns for the pane.
Keep the query, filters, selected file and first visible row. Changing
the view should never run the search again.

Read a bounded sample when the selection changes with the pane open.
A window exposure should draw the cached sample without opening a file.
Discard it when the folder is rescanned, even if the same row number is
still selected. In Scout we sampled up to 512 bytes from the data fork
of a non-alias `TEXT` file. A type code alone cannot guarantee readable
text. Distinguish an empty file from an unreadable one and clear the
previous excerpt when there is no match.

Try a query with one more result than fits. Select the last row, toggle
the pane by mouse and keyboard, then reveal the file in Finder. Check the
name and scroll position as well as which file Finder selected.

### Let people try a command without losing their draft

An example in a SheepShell worksheet has two parts. Double-clicking
`ls --forks` puts just the command into the input field. Its explanation
stays on the page. Return runs it. Mark which rows can be recalled when
creating them. A line printed by a file may look like a command too.

Keep the draft, transcript and reference material separate. An early
prototype let people recover a draft after browsing History, yet clicking
List Forks erased it. The toolbar can run a command directly while the
input field keeps its text. A temporary guide also needs its own rows.
Appending examples to a fixed-size transcript eventually pushes out real
results and changes what Save Log writes.

Type half a command, recall an example, then restore the draft. Try a
toolbar action. Select output by keyboard, copy it and return to input
with Escape. Verify the draft after each step. Open History and save
the log. Compare the saved rows with the same session without browsing.

Try a black system highlight on a dark page. Even when the selected text
is legible, the edges of a multi-row selection can be hard to see.
Keep the system highlight and mark the selected row numbers in the margin.

### Say which item each command uses

In the ScriptDeck trial, a person could select Answer in the library,
then look back at a Rehearsal result. Run should still run Answer.
Copy and Save should use the Rehearsal result on screen. Keep both
selections visible. Show the script name by Run and the run number
with the result. A changing status line alone is easy to miss.

Keep the result text, file identity, diagnostics and truncation flag
together when a run finishes. Page through that text without adding
display line breaks to the clipboard. If only a prefix was retained,
say so before someone copies it. Checking a file's catalog ID, date
and fork sizes again before Run catches some replacements. Matching
metadata cannot establish that a script is safe.

Save a result, select another script, browse back and save again.
Compare the two files byte for byte, including the original run number.
Cancel a Save dialog, then run the selected script. Check that browsing
history neither executed the previous script nor changed the next one.

### Give a failed transfer a useful next step

In the SheepFetch trial, importing a file twice made the queue's
completed count drop. The second import had correctly left the first
copy alone. Keep the last attempt separate from what you know about
the file on disk. A count of items tried and waiting stays meaningful
even when an item takes several attempts.

Offer Retry after a stop or timeout. When a file already exists,
suggest Verify or another destination. A collision on a temporary
name says nothing about the destination. If the size check failed
before hashing, show the size error where the digest verdict would
usually appear. Group long checksums into aligned blocks and underline
differences so people can compare them without relying on color.

Import a file, repeat the import and verify the original. Stop a larger
transfer, select another row and return. Check that the stopped row still
explains what happened. Retry, compare the saved bytes with the source
and look for leftover temporary files. A matching digest alone cannot
tell you whether the final rename succeeded.

### Separate the archive from its contents

An archive has its own size and Finder type. Show those until you
have checked what is inside. In the SheepArchive trial, the 100,570-byte
archive contained a 97,508-byte data fork and a 2,934-byte resource
fork. The remaining 128 bytes belonged to the header and checksum.
Label the numbers so a user can tell which file they describe.

After Verify, show the stored name and proposed destination. A preview
cannot promise that a name is free. Check again on Restore and show
where the file went only after the final rename succeeds. Change the
target and make sure the new folder never inherits the old confirmation.
Test with a single damaged resource byte, then a good copy and a duplicate.
Compare both restored forks, type, creator, stable flags and dates.

### Keep a failed check with the package

In a package installer, show the selected release, installed version and
rollback version together. Selecting release 3 can mean “install 3” while
Roll Back would restore version 1 from the receipts for that title. Name
the version Roll Back will restore.

Try installing 1, upgrading to 2 and checking a damaged 3. Switch rows,
return to 3 and roll back. The success message belongs to the rollback.
Keep the failed check beside 3 and dim Install for that row. Leave Verify
available so the user can check a replacement. Even after a successful
Verify, check the bytes again at install time.

### Check the feel of a document app

- Group Open, Save and Close in File. Put Undo first in Edit, followed by
  the standard clipboard commands. Group search commands separately after
  those. Disable Cut, Copy and Clear without a selection. Select text, use Clear,
  then Undo. Check that the selection returns and the Clipboard stays intact. Try shortcuts from
  both the document and a search field. See [Apple's standard menus, figures
  4-72 and 4-73](https://vintageapple.org/inside_r/pdf/Human_Interface_Guidelines_1992.pdf#page=134).
- Fit the smallest supported desktop first. Align labels and fields, leave
  room for the focus ring and measure text in the actual font. Try a long
  filename and the longest status, including a failure. Use an ellipsis to
  shorten a title if needed. Keep the recovery action visible.
- Give the active field a visible focus cue. Switch windows and back. The
  caret and ring should agree with where typing goes. Escape should leave
  an auxiliary field without changing the document. See [Apple's focus
  example](https://dev.os9.ca/techpubs/mac/pdf/HIGOS8Guidelines.pdf#page=66).
- For Finder drops, outline only an eligible destination. Clear the outline
  on exit and cancellation. Recheck on release, then share Open's content
  validation. Metadata alone cannot prove a file is usable. See [Apple's
  Drag Manager article in develop 16](https://vintageapple.org/develop/pdf/develop-16_9312_December_1993.pdf#page=69).

### Compare Platinum and Kaleidoscope

Use the same binary and data. Match the resolution before comparing layout.
Take a second pass at 640 × 480. Repeat the same task under Platinum and
Onyx, recording any unexpected difference in behavior as well as appearance.

1. Inspect the active and inactive title bar, menus, button faces, disabled
   labels, scroll bars, field frames and focus cues. These should follow
   the system where supported. Registering with Appearance does not theme
   arbitrary QuickDraw pixels.
2. Check the deliberately fixed areas separately. A white document, a chart
   or an illustration may stay light on Onyx. Keep text and background
   together, provide a label for each color cue, and inspect selection,
   borders and the transition to the surrounding window.
3. Try the task with the Control Strip moved, a window covering part of
   the content and a long document. Check the result after exposure.
   Save comparable evidence of normal, focused, disabled and failure states.
   Note the actual theme, resolution and remaining exceptions. One scheme
   cannot establish compatibility with every Kaleidoscope installation.

These are review criteria. Existing apps vary in how far they meet them.

`SetThemeWindowBackground` paints the window erase area but leaves the
GrafPort's `bkColor` at default `whiteColor` (`#FFFFFF`). Classic Appearance
Manager CDEFs (checkboxes, sliders, popups and tabs) erase their control
bounds with the current port background during draw, track, title, value,
visibility and hilite calls, leaving white boxes behind controls on themed
windows. Wrap custom Control Manager calls with `LabThemeBackground` and
`LabRestoreBackground` from [LabKit](../kit/SheepKit/LabKit.h). LabKit
already wraps its own control operations and `LabPaletteHit`.

### Handle zero-document lifecycles and auxiliary chrome

Multi-document classic Mac applications stay running after the user closes the
last document window (`active_doc == NULL`). Make sure `File > New` and
`File > Open` allocate a fresh document slot even when no document window
exists, and keep `Window` palette toggles enabled with zero documents open.

Order auxiliary `plainDBox` chrome bars (such as document tab strips and
contextual task bars) behind the active document window, and hide them whenever
the open document count reaches zero. Leaving an orphaned borderless utility
bar visible with no documents causes focus bounce with Finder and breaks menu
commands.

For single-window tabbed utilities (such as a browser), define an explicit
last-tab `Command-W` behavior: closing the last tab should close the window (or
quit a single-window app) rather than silently respawning a home tab.

### Prefer native Platinum controls and keep core palettes visible at 640 × 480

With the pinned Retro68 fork and Multiversal interfaces on `main`, build
toolbars and scrollbars with real Control Manager controls
(`kControlPushButtonProc`, and `kControlScrollBarLiveProc` with
`SetControlViewSize` and a live `ControlActionUPP`) instead of hand-drawn
QuickDraw boxes. Wrap custom Control Manager draw, track, title, value, and
hilite calls with `LabThemeBackground` and `LabRestoreBackground` as described
above, and never call `SetThemeWindowBackground(..., true)` inside an update
handler (it invalidates the window and loops repaints).

Keep primary workspace palettes (such as Tools and Layers in a document editor)
visible by default even on 640 × 480 desktops with non-overlapping initial
bounds, rather than hiding them behind menus on small screens.

## Checks worth doing by hand

### A button should let you change your mind

Press a button, drag outside and release. Nothing should happen. Repeat,
drag back inside and release. The highlight should return and the command
should run once. Try its keyboard equivalent, then click the window while
another app is in front. Check that activation alone doesn't commit an edit.

Use a native control where possible. [LabKit](../kit/SheepKit/LabKit.c)
tracks the press and dispatches the accepted action. Don't also perform it
on mouse-down. See the [1997 Mac OS 8 Human Interface Guidelines, p. 22](https://dev.os9.ca/techpubs/mac/pdf/HIGOS8Guidelines.pdf#page=22)
and the [TrackControl reference](https://dev.os9.ca/techpubs/mac/Toolbox/Toolbox-332.html).

### Draw from state and leave time for other work

QuickDraw keeps the last foreground color in the port. In SheepArchive,
a recessed color swatch finished by drawing a white edge. The next fork
label and byte count vanished against white paper. Set the text color
after drawing the swatch, even when the font has not changed. Inspect
the labels beside the artwork at actual size in both appearances.

Cover part of the window, change the data and uncover it. Pause live updates
before comparing a crop with a clean repaint. Scroll and reverse the sort.
Try 640 × 480 in Platinum and Onyx with the Control Strip moved up. A footer
can disappear. Keep essential state beside its control. Compare each theme
with itself. Custom QuickDraw content needs its own legibility check.

Hold a menu open during a scan or playback. The ordinary idle callback can
stop running inside tracking. Release outside, cancel and retry. Don't count
on a larger buffer to cover an arbitrary pause. Keep disk reads out of the
interrupt callback. See [SheepMonitor's repaint check](development.md#repainting-a-live-list),
[CueSheet's refill rules](stream.md) and [Inside Macintosh: Sound](https://vintageapple.org/inside_r/pdf/Sound_1994.pdf).
For drawing alternatives, compare [Pit's regions and offscreen lesson](https://td5.390er.de/macintosh-think-c-full-power-tutorial/lesson-16-quickdraw-shapes-regions-offscreen/)
with [Imaging With QuickDraw](https://vintageapple.org/inside_r/pdf/Imaging_With_QuickDraw_1994.pdf).

### Check what happens after mouse-up

For a fling, test a short flick, a slow drag and a hold before release.
Watch the object after the pointer stops. A loop can poll the same position
many times during one tick. A fixed number of polls can therefore hold
only one timestamp and give a moving hand zero velocity. Keep samples
from distinct guest ticks, handle a zero interval and clear stale motion
after a deliberate hold. Compare the on-screen result with the model.
A test that starts with a known velocity skips the gesture entirely.

### Locate the failure in a moving view

In three Mac OS 9.2.2 throws, one toy's ball changed position but showed
no sustained motion after release. The captures began after the host sent
mouse-up, so they cannot establish when the guest sampled the pointer.
Another counted impacts while the object disappeared near the bottom.
Both compiled and opened. Test the stages separately to find the fix.

| Observation | Check next |
| --- | --- |
| The object follows the hand but stops at mouse-up | Compare the last distinct sample times, positions and release velocity. Repeat with a short flick and a deliberate hold. |
| A built-in launch works but a drag fails | Compare the initial velocities from the two input paths. A working launch alone cannot validate a drag. |
| The count changes while the object is missing | Pause at each boundary. Compare direct and buffered drawing with the same state and clip. |
| A whole field disappears in a capture | Check adjacent frames and a settled repaint. A capture between erase and redraw cannot establish persistent corruption or its cause. |

Anchor captures to a visible change, such as a marker arriving in the next
corner. A fixed delay after a keystroke can capture the previous state.
A timeout can mean the guest acted but the reply was lost. Bound any mouse
hold and ensure release on failure. Inspect the selection, document or saved
result before repeating a click or keystroke. Preserve the interrupted
attempt and restore a known state before rerunning the test.

### Check all four edges of an inset drawing

If a chart or sprite vanishes near the right or bottom edge, check which
port owns each coordinate. A 320 × 176 buffer with a zero origin ends at
(320, 176), even if the field starts at (24, 48) in the window. Using the
window rectangle for both sides of the copy can sample outside the buffer.
A centered object can look fine while the edges are missing.

[EdgeTest](../tests/EdgeTest.c) draws in buffer coordinates, restores the
window port and device, then copies into the inset destination. It leaves
the window's update clip in place. If allocation or locking fails, it draws
the same scene directly at the window offset. Its source and destination
use QuickDraw's top, left, bottom, right field order.

```c
static const Rect source = {0, 0, 176, 320};
static const Rect field = {48, 24, 224, 344};
```

[Run the four-corner check](regression.md#quickdraw-edges) with both paths.
A simulation test can verify the object's position while the pixels are
still wrong.

### Keep the detail that helps someone read the chart

Check the smallest nonzero value and the largest value at actual size.
In a SheepMonitor prototype, a recessed track showed the available range.
Short quarter marks remained visible over both the fill and the empty
track. A two-pixel bar was still distinguishable from an empty row. Keep
the exact byte count beside the bar so rounding never becomes the reading.

Then read across the headings. At 640 × 480, “Max” and “Partition bytes”
looked like one label. Shortening the column to “Partition” and stating
the units once below the table kept the full scale and the application names.
Check a long name too. A wider chart takes space from somewhere.

Choose the drawing buffer separately from the design. In that prototype
the whole table took 570 × 253 pixels. Buffering just the bars took
126 × 230, roughly 113 KiB versus 563 KiB at four bytes per pixel before
padding and overhead. Paint the surrounding rows right up to the chart
and clear unused slots inside it when the list shrinks.

Pause, sort twice, then open and cancel Export. Compare the restored table
with the paused one. Repeat with direct drawing. Match row order and stripe
parity when comparing captures. Identical settled pixels tell you nothing
about flicker during refresh. Check that separately while the values change.

### Name the whole behind a percentage

A SheepDisk prototype used tile area for an item's share of a folder
and a small bar for the split between that item's two forks. Those are
different comparisons. Keep a key beside the exact counts and name the
active map in the selection details. A permanent side panel can cost
enough width to hide the very names people are trying to compare.

Try a file with 31,000 data bytes and 419,000 resource bytes in a folder
with 3,000,000 bytes overall and 729,000 resource bytes. The file occupies
15% of the combined map. Switch to resources and reselect it. Its share
is now about 57%, yet its two counts must stay the same. Inside the file
itself, resources account for 93% of its bytes. Hide the split
bars on single-fork tiles so they cannot be mistaken for a second scale.

On a tall, narrow tile, try wrapping the name at a space before shortening
it. Reserve room for the percentage and check the smallest tiles too.
Let someone select a tiny item by typing its name and see the same details
they would get by clicking it.

### Make replay independent of the starting view

In [SheepMonitor](recordable-views.md), start in partition order. Record
**Sort** (Command-T) once. Stop recording, switch back to partition order
and replay twice. Both runs should leave the list in name order. A toggle
can pass the first replay and undo it on the second. Send one semantic event
for a committed action. Never resend from its handler or retry a timeout
blindly. The action may already have happened.

In a scratch checkout, change the text and length passed to AEPutParamPtr
in [recordResult](../kit/SheepKit/Record.h) to `"wrong", 5`. Leave the
application state alone. Run `make test` and expect [checkStatus](../tests/record.c)
to fail. Restore the original code and rerun. In Script Editor, ask the
installed app for `monitor status` and check its sort order in the reply.
Host doubles cannot check delivery or the dictionary
that the user sees. Follow the [recording exercise](recordable-first.md)
and [SheepDisk example](recordable-disk.md). Read chapter 9, “Recording Apple
Events”, in [Interapplication Communication](https://vintageapple.org/inside_r/pdf/Interapplication_Comm_1993.pdf)
and [Pit's recordable SplashDemo](https://td5.390er.de/macintosh-think-c-full-power-tutorial/lesson-14-recordable-splashdemo/).

### Prove what arrived and what ran

A working launch can hide an old executable. Check the creator, type and both
forks after a Finder copy. Run the [first app fork test](../tests/first_app_forks.py)
after `make first-app` to change each fork separately and require rejection.
For replacement or rollback, also try a different file at the old path. Never clean up a substitute by name alone. Use disposable
fixtures for [write safety checks](start-here.md#write-safety-regression-checks).
See [Inside Macintosh: Files](https://vintageapple.org/inside_r/pdf/Files_1992.pdf).

The [PowerPC probe](development.md#shortening-the-build-and-launch-cycle)
checks one computed answer with a fresh identifier. It cannot certify sound
output or a complete installation. Retest the installed app with sharing off
and the disc ejected. Keep host-only actions optional and check the
[standalone path](compatibility.md) on a [second emulator](qemu.md).

## Where to look next

- [Vintage Apple's revised Inside Macintosh shelf](https://vintageapple.org/inside_r/)
  indexes the manuals by manager. For a movable Handle, consult
  [Memory](https://vintageapple.org/inside_r/pdf/Memory_1992.pdf) before
  keeping a dereferenced pointer across an allocation. Check declarations
  and calling conventions against the [pinned build](development.md#boundaries).
- [New Old World Toolbox UI](https://github.com/thisoldmac/new-old-world/blob/574d2dfc838f15788c295fd100a7ba9211124b97/skills/classic-mac-toolbox-ui/SKILL.md)
  and [Toolbox Platform](https://github.com/thisoldmac/new-old-world/blob/574d2dfc838f15788c295fd100a7ba9211124b97/skills/classic-mac-toolbox-platform/SKILL.md)
  offer review questions about redraws, callbacks and deployment. Use the
  [bibliography](https://github.com/thisoldmac/new-old-world/blob/574d2dfc838f15788c295fd100a7ba9211124b97/skills/classic-mac-toolbox-ui/references/verification.md#primary-sources)
  to follow a rule back to Apple. The [extraction notes](https://github.com/thisoldmac/new-old-world/blob/574d2dfc838f15788c295fd100a7ba9211124b97/skills/PROVENANCE.md)
  explain why the original commit alone cannot reproduce these files.
- [Retro68's interface switching notes](https://github.com/autc04/Retro68/blob/195f854709fe44307f64953c79a9d30bebcdc0ac/.agents/skills/retro68-build-and-switch-interfaces/SKILL.md)
  help diagnose stale libraries. Recheck 68K assumptions on PowerPC.
  [AppleBridge's Illustrator experiment](https://td5.390er.de/applebridge/virtual-mouse-power-mac-g4-illustrator-8/)
  is useful when a click succeeds but a drag fails. Verify the resulting
  document state and arrange a bounded release before automating a hold.

### When to use a skill

Start with the task and a working example. For a first native window, read
[SheepCount](../examples/SheepCount/SheepCount.c). For an inset view, run
[EdgeTest](regression.md#quickdraw-edges). Use the references above to answer
a specific question, such as which port owns a rectangle. Check the answer
against the pinned headers and the running PowerPC build. No skill or bridge
is required for this workflow.

In one drawing trial, three agents using the same model, source and build
helper all made the same inset error. One used the handbook, one read the
Toolbox skills and one used both. We supplied the skills as reading
material. This tested neither automatic discovery nor the revised example.

In a separate SheepEdit exercise, two agents used the same guest harness.
Only one got a pilot automation skill. Both inspected the screen after a
simulated timeout and saved the expected 20 bytes without duplicate input.
That supports starting with the existing harness for this task. It says
little about setting up a guest from scratch.

| What keeps going wrong? | Smallest useful change |
| --- | --- |
| People disagree about the intended behavior | Put one example and its expected result in the design guide. |
| People know the rule but still ship the bug | Add a failing case to a host test or a repeatable guest exercise. |
| Two apps implement the same proven behavior | Consider moving that behavior and its tests into SheepKit. |
| People miss an existing check | Link it from the task entry point. If fresh contributors still miss it, try a short skill that routes to the same check. |

To evaluate a proposed skill, give fresh contributors the same task, source,
time and tool permissions. Record whether they found the check, what they
changed because of it and whether the defect survived. Assess the running
app separately from the work needed to build it. Record any coordinator
intervention. Keep the technical rule in one place.
