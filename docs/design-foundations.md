# Visual foundations

Start with the [application design guide](application-design.md). These are SheepStation
conventions for late Mac OS 9. A transfer meter and an audio timeline should look
distinctive. Their buttons, menu commands and selection feedback should feel familiar.

## Rules for every window

- Let the system draw standard controls. In LabKit, call [LabSurface and LabText](../kit/SheepKit/LabKit.c)
  together on repaint for the surrounding window. A fixed dark label can disappear on Onyx.
- Give custom content its own foreground and background. For a selected row in
  a classic Mac OS list, [labSelection(0) and labSelection(1)](../kit/SheepKit/Selection.h)
  return the user's highlight and a contrasting text color. Apply that text color
  to every selected cell, including warnings. Keep a word or symbol for each warning.
- Measure in the active port after setting the font. Reserve space for controls
  and the scroll bar first. Clip long names before they collide with values.
  Right-align comparable numbers and give units in the heading or beside the value.
- Use the same geometry for painting, hit testing and invalidation. Check a narrow
  window with long names, maximum values and a selection on the last visible row.

## Starting dimensions and type

Choose one heading. Both helpers request icon family 128, shorten
the title to fit before the first control and reclaim the icon space if plotting fails.
Check that the application actually supplies icon 128. A private SheepOverview
build without this resource displayed an unrelated icon under both themes.
A successful draw alone cannot establish that the artwork belongs to the app.
If no icon is bundled, draw a purpose-built heading or use plain text.

Positions below are local QuickDraw pixels. Text positions give the baseline.

| Use | Starting point | Example |
| --- | --- | --- |
| Title with mode or task | [familyBar](../kit/SheepKit/Family.h) places a 32 px icon at (9, 7), title at (46, 20), detail at (46, 35) and divider at y = 44. Geneva bold steps from 14 to 12 or 10 pt. Detail is 10 pt regular. | [PressCheck](../apps/PressCheck/PressCheck.c) |
| One-line heading | [familyHeading](../kit/SheepKit/Platinum.h) places a 16 px icon at (14, 15) and title at (38, 29). Geneva bold steps from 16 to 14 or 12 pt. | [SheepMonitor](../apps/SheepMonitor/Monitor.c) |
| Dense file list | Try 14 px outer margins, 12 px inset to the first label and 21 px rows. Set 10 pt Geneva on a baseline 15 px into each row. Use bold for headings and folder names. | [PressCheck](../apps/PressCheck/PressCheck.c) |

Use these dimensions as a starting layout. Native controls keep their own metrics.
For a compact window, preserve the current task and primary action before secondary
labels. A separate inspector can overlap the document on a small screen.

## Defaults for custom content

Use [Family.h](../kit/SheepKit/Family.h) constants in code. The RGB values below
are for comparing artwork. Choose a pair for a specific job and keep the same
meaning throughout its legend, instrument and detail view.

| Pair or group | Typical use |
| --- | --- |
| FamilyNight `#203042`, FamilyGrid `#374B5C` | Dark instrument surface and quiet rules. Use paper white for primary text. |
| FamilyMint `#ADDBC8`, FamilyHoney `#F5C587`, FamilyBlue `#96BFD8` | Light accents on Night. Mint and Honey can distinguish left and right channels with labels. |
| FamilyMist `#EAF0F2`, ink `#172139` | Alternate Mist and paper rows with dark [ink](../kit/SheepKit/Platinum.h) text. |
| FamilySky `#476988`, FamilySage `#457568`, FamilyRust `#A8583C` | Meter fill, verified result and problem marker. Pair the marker with an explicit result on the surrounding surface. |

## Artwork and review

Draw an original object that suggests the task. Start with a graphite contour,
soft gray case and a highlight from the upper left. Save saturated color for
one identifying detail. PressCheck and PressView share a color strip, differentiated
by a check and an eye. Draw 16 and 32 px versions separately. Inspect the mask
on light and dark backgrounds and check recognition in monochrome.
[Finder artwork](artwork.md) owns the source, palette conversion and registration steps.

Treat custom window treatments as experiments. The recessed switch in the
[control panel study](artwork.md#platinum-palette-study) belongs to that study.
Before adopting a new pattern, compare the same task under Platinum and Onyx at
640 × 480 and on a larger desktop. Include an inactive window, disabled controls
and a dark highlight. Record which combinations you actually exercised in the
[guest handoff](start-here.md#4-leave-the-next-person-a-record).
