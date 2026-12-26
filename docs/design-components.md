# SheepKit component catalogue

Start with the [application design guide](application-design.md). The C examples here use
[LabKit](../kit/SheepKit/LabKit.h) for controls and events and [Family.h](../kit/SheepKit/Family.h)
for drawing. See [SheepMonitor](../apps/SheepMonitor/Monitor.c) for a complete window from
`LabBeginSized` through `LabRun`. Use the dimensions returned by `LabBeginSized` when placing controls. It chooses between two supplied sizes. Check the smaller one against the actual desktop and Control Strip.

## Compose a reading

In this sketch of `paintForks`, the file Proof has 300 data bytes and 100 resource
bytes. The meter shows the split. The numbers let someone check each count.

![File Info with a system frame, Scan button, heading, three-to-one meter, exact byte counts and last scan status](figures/file-info.svg)

The system draws the frame and the native Scan button. Create the button separately
with `LabButton` at x = 180, the space reserved by `familyBar` below. The app supplies
the file icon at resource ID 128 and uses SheepKit to draw the heading, meter,
keys and footer. See [visual foundations](design-foundations.md#starting-dimensions-and-type)
for spacing and the fallback when the icon cannot be drawn.

Call this helper from a LabKit paint callback with a valid pair of cached fork sizes.
It assumes a plain document at least 480 by 180 pixels with no tabs. Keep file access
in the scan command. A failed read needs its own message, since two zeros describe an empty file.

```c
#include "Family.h"

static void paintForks(short w, short h, unsigned long data, unsigned long resource)
{
    boxFill(0, 0, w, h, LabSurface());
    familyBar(w, 180, "File Info", "Logical bytes");
    meter(14, 58, w - 28, 14, data, resource);
    familyKey(14, 96, sea, "Data");
    number(w / 2 - 14, 96, data);
    familyKey(w / 2, 96, grape, "Resource");
    number(w - 14, 96, resource);
    familyFooter(w, h, "Last completed scan", FamilySky);
}
```

- **Header and toolbar.** The second argument to `familyBar` is the left edge of the first reserved control area. Create the actual buttons once before `LabRun`. Check their return values. LabKit accepts up to 32 controls with distinct IDs from 1 through `LabQuit - 1`. Reuse the ID for the matching menu command. Use `LabEnable` to update both. Hiding a control leaves the menu separate. Guard the action itself for raw keys and script requests.
- **Meter.** [Platinum.h](../kit/SheepKit/Platinum.h) divides the strip between two quantities. For progress, pass completed and remaining bytes as in [SheepArchive](../apps/SheepArchive/Archive.c). Guard against subtracting a larger completed count from a smaller unsigned total. Show a separate result after verification.
- **Footer.** Reserve the bottom 31 pixels for `familyFooter`. It clips the message to the window width minus 205 pixels. Put the result first and keep longer recovery instructions in the body.

## Choose a control

| Need | Working source and checks |
| --- | --- |
| Scroll a list | [Scout](../apps/Scout/Scout.c) uses `reveal` to bring a selection into view and `repaint` to clamp the first visible row and set `LabRange`. Reuse the row pitch for drawing and hit testing. Test an empty list and the last partial page. |
| Switch between related views | [PressView](../apps/PressView/report.h) uses ClassicUI tabs with zero-based indices. Returning from Favorites to Browse or Details restores the selected favorite’s page. A first visit starts at the top. Returning to a page restores its selection and scroll position. A jump to a specific item brings that row into view. The separate [LabTabs](../kit/SheepKit/LabKit.c) C helper starts at 1. LabKit draws tabs before client paint, so filling the entire window as above would erase them. |
| Save a report | [Scout’s saveResults](../apps/Scout/Scout.c) distinguishes cancellation, name collision and write failure. [LabSaveText](../kit/SheepKit/LabSave.h) creates a new file. Give users a chance to choose another name. |
| Close a modified document | [SheepEdit](../apps/SheepEdit/Editor.c) uses `LabAskSave` in `LabMayClose`. Keep the document open if a requested save fails or is canceled. Use [SheepEdit’s target](../family.cmake) as a model. It links [SheepKit with LAB_DOCUMENT](../CMakeLists.txt), which supplies the prompt. Your app must define `LabMayClose`, `LabDocumentActivate` and `LabDocumentDispose`. |

## Detached inspectors

The [PressCheck target](../family.cmake) compiles LabKit with `LAB_PALETTE` and links WindowsLib. Follow [File Info](../apps/PressCheck/Inspector.h) for a read-only inspector. The document remains the owner of the selection.

1. Give each view a zero-initialized, long-lived `LabPalette`, a distinct preferences filename and a Window menu shortcut. [LabKit](../kit/SheepKit/Palettes.inc) accepts up to four palettes.
2. For new views, call `LabPaletteOpen` on first idle as in [SheepDisk](../apps/SheepDisk/Palette.h). Some older views open before `LabRun`, so their draw callbacks must already have valid state. Keep the main task usable if creation fails.
3. Draw from the cached selection. Call `LabPaletteRefresh` when it changes. Check that closing, rescanning and reopening cannot show stale details.
