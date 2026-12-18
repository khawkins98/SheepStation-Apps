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

| Responsibility | Where to put it | What to avoid |
| --- | --- | --- |
| Document and selection | Keep content, dirty state, selection and undo with the app. Validate new input before replacing them. | Letting a failed open, rejected drop or cancelled dialog reset a document. |
| Commands | Share one action between menu, control and keyboard. Derive availability from the selection, focus and busy state. | Making the user click an unavailable command to learn why it cannot run. |
| Window and events | Use [LabKit](../kit/SheepKit/LabKit.c) for activation, event dispatch, native controls and invalidation. Use [document hooks](development.md#boundaries) for close decisions and cleanup. | Disposing a window while callbacks can still draw into it, or handling Quit differently from the close box. |
| Drawing | Paint from current state. Use [Appearance colors and standard controls](../kit/SheepKit/LabKit.h) for the interface. Use custom drawing for content such as the [Monitor chart](../apps/SheepMonitor/Monitor.c). | Drawing a fake system button, or pairing a fixed foreground with an unpredictable themed background. |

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

These are reading suggestions. No skill, bridge or extra service is required.
When a mistake recurs, add the smallest check that would have caught it.
If the check exists but contributors miss it, link it from the task they
start with. Consider a skill pointing to the same guide only if discovery
still fails across different changes. Keep the technical rule in one place.
