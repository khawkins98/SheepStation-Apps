# What makes an application feel like Mac OS 9?

Imagine a stage manager playing the first sound cue while correcting a note
on the second. They press Return. Will the editor finish the note or start
another sound? A good Macintosh application makes the answer visible before
they press the key.

These eight principles are a design guide for SheepStation Apps. They
describe the experience we want. Individual applications support different
parts of it. The [SheepStation design system](application-design.md) translates these principles into window and component choices. For implementation examples, tests and original Apple manuals,
see [Building for the classic Mac](classic-practice.md).

## Design for the late Mac OS 9 desktop

Our reference point includes both Apple's spare utilities and the more
elaborate applications people used for sustained work. A SimpleText-style
page suits a quick note. For a source editor, keep frequently used
programming tools in plain sight. A toolbar, a visible Find field
and marks beside matching lines can all feel at home on a Platinum desktop.

Judge the layout by what someone can do at a glance. Can they see the
current search, spot the other matches and get back to editing without
losing their place? Group related controls, give the document visual
priority and keep familiar commands in the menus. See the
[SheepEdit comparison](classic-practice.md#decide-which-tools-stay-visible).

## 1. Let the system dress the window

Use standard controls for familiar jobs. Let Appearance draw frames and
focus rings, and respect the user's selection colors. Save custom drawing
for the application's subject, such as a waveform, disk map or timeline.

A Kaleidoscope scheme can change the buttons while leaving your own drawing
untouched. In Platinum and Onyx, look at the edges where the two meet.
Can you still read the label on a disabled button? Does a selected row
remain legible? Pair each custom foreground with a suitable background.

## 2. Show where the next keystroke goes

Activation tells you which window is in front. Focus tells you which part
of that window receives typing. Selection tells you what an action affects.
Keep the three decisions separate.

In SheepShell you might select output to copy, then return to the prompt.
The highlight, insertion point, Edit menu and status line should agree
about that transition. Switch applications and back. The focus ring should
disappear while inactive and return to the right field.

## 3. Give each command one meaning

A menu teaches people what they can do. A button makes a frequent action
easy to reach. A keyboard equivalent lets an experienced user do it quickly.
Route all three through the same decision about availability and the same
operation.

In a two-pane file utility, show the source and destination before Copy.
If both panes show the same folder, dim Copy everywhere. Check again when
the operation starts because the disk may have changed.

## 4. Protect the work in memory

A document is the user's current work. The file on disk holds the last
version they saved. If those differ, protect the current work on every
route out, including New, Open, the close box and Quit.

| Choice | What should happen |
| --- | --- |
| Save | Continue only after a successful write. Canceling the file dialog or encountering a full disk leaves the edits available. |
| Don't Save | Allow this one close or replacement. If Open is then canceled or the new file is unreadable, keep the old document and its unsaved state. |
| Cancel | Return to the same document, selection and editing context. |

A useful test is to cancel twice. Cancel the save destination, then try
closing again. Does the application still remember that the work changed?

## 5. Make ordinary text editing ordinary

Start with the Macintosh TextEdit Manager for an editable field. It supplies
the caret, selection and text editing primitives. The application still
decides which commands are available and how to handle the Clipboard.

Try selecting a search term, copying it and pasting a replacement. Copy
should leave the results alone. Paste should update them. Pasting several
lines into a command prompt should never execute a command by surprise.

## 6. Give time back to the Mac

Classic Mac OS relies on applications to yield time to one another.
Break a long scan into small pieces and return to the event loop between
them. Redraw from the current state when another window uncovers yours.
Keep Stop reachable and distinguish partial results from completed ones.

In the stage manager's window, label the playing cue and the cue being
edited separately. Return should finish an active edit. If a modal dialog
would interrupt playback, explain how to stop safely before opening it.

## 7. Treat a Finder file as a whole object

A classic application can store executable code in its data fork and icons,
menus or dialogs in its resource fork. Losing either can leave a file that
looks plausible in a listing but no longer works.

For a copy operation, compare both forks and the Finder information you
promise to preserve, including type and creator. Then open the copy in the
guest. Test dropping a document on an open window separately from dropping
it on the Finder icon. Those paths can fail independently.

## 8. Give scripts the same vocabulary as people

A useful script says which folder to scan and which report to save. It
should work even if the user moved the window. Give Apple Events the same
command logic as the interface, including error handling and cancellation.

Scriptability means a script can ask the application to act. Recordability
also lets Script Editor capture an action performed in the interface.
Record one operation, change the starting view and replay it. Check the
result and verify that the application performed the operation exactly once.

## Where the pieces belong

| Layer | Responsibility |
| --- | --- |
| Mac OS Toolbox | Windows, controls, TextEdit, drawing, file dialogs and Apple Events |
| [SheepKit](development.md#boundaries) | Shared behavior such as event dispatch and control state, once more than one app needs it |
| Application | The document, selection, commands, domain rules and distinctive content |
| [Review and tests](classic-practice.md#design-the-window-before-drawing-it) | Evidence that a person can finish, cancel and recover from a task in the running application |

For a first review, pick one everyday task. Complete it with the mouse,
repeat it with the keyboard, then interrupt it halfway through. Ask what
the person can see, what they can still change and what actually reached
the disk. That small exercise often reveals more than a finished screenshot.
