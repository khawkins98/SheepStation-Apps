# Interaction patterns for SheepStation applications

Use these defaults when designing a feature. The examples describe design studies.
Check the [family guide](family.md) and the target checkout for available commands.
See the [SheepKit palette example](design-components.md#detached-inspectors) for implementation details.

## Decide what stays in view

Keep the primary task usable with all palettes closed. Keep frequent commands,
their targets and the last outcome together. Give each extra window a purpose.

Close the palette and check what actually becomes visible. Hiding a floating
playlist may expose the Finder without adding a single column to the waveform.
Keep the measure beside the bars in SheepDisk so the ranking still makes sense
with the inspector closed or covering the toolbar. Give exact bytes alongside
rounded shares so readers can resolve ties.

Distinguish an empty result from a missing measurement. PressCheck shows a dash
until a scan completes. ScriptDeck suggests how to get a script when there is
nothing to select.

| When someone needs to… | Choose | What changes with the selection? |
| --- | --- | --- |
| Compare many items | Document list | Keep comparable values aligned. In SheepCommander, changing copy direction swaps From and To labels while both folders stay put. |
| Examine one item alongside the list | Detached inspector | Follow the document selection. In SheepDisk, [name the whole behind each percentage](classic-practice.md#name-the-whole-behind-a-percentage), such as the file's share of the folder's resource bytes. |
| Watch an ongoing operation | Separate monitor | Follow the operation. SheepFetch's Rate Meter covers incoming traffic across attempts while Transfer Info follows a single row. |
| Consult a second source | Reference palette | Own a separate selection. In ScriptDeck, Copy Name refers to the dictionary verb, Copy Result to the rehearsal and Run to the script. |

Use the same movable, closable inspector at every resolution. On first launch,
show a central inspector beside the document when it fits. On a small desktop,
allow overlap below the primary controls. If that would hide Stop or the
only useful part of the list, open the inspector on request. Keep both title
bars reachable. Give extra palettes staggered positions and open them on demand.

- Give each palette a named Show or Hide command in the Window menu. Closing one leaves the document, other palettes and work intact.
- Restore visibility and position independently. Validate saved bounds against the usable screen on every restore. Test a display change while running separately. Honor an explicit Hide even if the saved position no longer fits. Fall back to usable placement if preferences fail.
- Hide utility windows when another app takes over. On return, raise only previously visible palettes. A single click on an exposed document button should still work.
- Paint from the same snapshot as the document. Refresh on a change of state. Exposing a covered window should never trigger another scan or change a control.

## Route input to the right owner

Share command handling and availability across menus, buttons, keyboard and
scripts. Show shortcuts in menus. Give one editor the caret. Keep the selection
that typing will replace visible even when a floating window is in front.

- **Return** finishes an active edit before any document shortcut can fire. In CueSheet, editing the Armed cue leaves the Live cue playing.
- **Escape** acts in the current context. In SheepEdit it returns from Find to the document. During an interruptible job, offer a visible Stop or Pause and say which action Escape performs.
- **Playback** follows the requested scope. WaveDeck stops auditioning at the selection boundary even during sequential playback.
- **History and paste** let someone prepare a command. In SheepShell, Return runs it. Down past the newest history entry restores the original draft, even after several recalls.
- **Copy** names its target when several views have selections. Make the promised text available after quitting the sender and disclose any truncation.

## Preserve identity across views

Track an object by its identity through sorting, refresh and paging. In
SheepMonitor, follow the process serial number and clear its history on exit.
In PressView Favorites, show relative paths so two files called Proof remain
distinguishable. Give companion apps the same shortcut and meaning for shared
actions. Command-J in the PressCheck and PressView trials steps through the
same changes and alias risks, bringing each destination into view across pages.

Separate a saved query from an export of its matches. When Scout recalls a
search, restore scope, field, filters and counts together. If a lookup fails,
clear stale details belonging to that lookup and preserve unrelated work.

## Show what completed and how to recover

1. **Before committing**, name source and destination. In TimeCapsule, preview the actual restore source, recheck it on confirmation and restore the previous selection on Cancel. Follow the [document protection rules](mac-os-9-design.md#4-protect-the-work-in-memory) when replacing unsaved work.
2. **During work**, return regularly to the event loop. Label progress by unit and scope. In Sheep Update, the bar tracks one file and the count tracks committed installations. Keep cancellation reachable while progress stalls.
3. **When reporting**, distinguish unchecked, verified and failed. In SheepArchive, label the parcel separately from its contents. In the [PressCheck example](design-gallery.md#a-document-and-its-inspector), leave current sizes blank for a missing file and show earlier values as baseline. Zero means an existing empty fork.
4. **After interruption**, retain the affected item, completed work, skipped items and safe next step. Keep automatic refresh from erasing the explanation. Retry against current state, preserve prior successes and refuse silent replacement.

When [PressView](family.md#pressview) cannot open a new report, the
status line names the report still on screen. The reader can see that
`Proof13.txt` belongs to the previous report, `printreport`, and continue
on page 2 without reopening it.

![PressView retaining the selected row with the message Cannot read report. Still viewing printreport.](https://media.allaboutken.com/n/sheepstation/apps/pressview-open-error.png)

For hands-on exercises see [classic application checks](classic-practice.md#design-the-window-before-drawing-it).
