# SheepStation Macintosh Design System

Design a tool someone could use all afternoon on a Mac OS 9 desktop. Start with the [Mac OS 9 principles](mac-os-9-design.md) for platform behavior. Use this guide for the choices that make our applications feel related.

## Design philosophy

Aim for the best late Platinum utilities. A window can be information rich and still feel calm. Put the object being worked on first, group the actions that affect it and leave the outcome in view. Let the system draw familiar controls. Spend custom drawing on the part that makes this particular tool useful, such as a disk map, waveform or comparison of two forks.

Start by writing down what the user wants to do, what they must see at the same time and how they will know it worked. Sketch those three things together. If another view would help, give it one question to answer. A small counter may only need two buttons.

## Choose a reference

| Decision | Open |
| --- | --- |
| How should it look under Platinum and another appearance? | [Visual foundations](design-foundations.md) |
| Who draws each part of the window? | [Annotated File Info window and sample code](design-components.md#compose-a-reading) |
| Which code can I reuse on this branch? | [Component catalogue](design-components.md) |
| Where should file sizes go? | [Compare four layouts](design-gallery.md#compare-file-sizes) |
| Should this stay in the document or open in a palette? | [Choose a window](design-interactions.md#decide-what-stays-in-view) |
| How should selection, commands and recovery work? | [Interaction patterns](design-interactions.md) |
| What did other designs gain or lose? | [Annotated gallery](design-gallery.md) and [window studies](design-studies.md) |

## Review a working application

1. Start clean. Identify the selected object, the enabled action and the result without reading the manual. Try the same job by mouse and keyboard.
2. Use Platinum and another appearance such as Onyx. Try 640 × 480, 800 × 600 and 1024 × 768. Record the actual window bounds. Include the menu bar, borders, Control Strip and any overlap.
3. Cover and expose the document. Switch to Finder and back. [Close every palette](regression.md#compact-desktop-checks). Can you still choose the target, finish the primary task and tell whether it worked? Then reopen a palette, move it to the far edge and relaunch on a smaller desktop.
4. Force a realistic failure on disposable data. Verify what survived, what changed and how to retry. Check the actual result separately from the message.
5. Record the revision, scenario, observations and untested cases. Use the [classic checks](classic-practice.md#design-the-window-before-drawing-it) and [regression guide](regression.md) for implementation checks. Keep guest captures local.

## When a design changes

Update the reference that owns the decision. Add a short example when it teaches a different choice. Keep build-specific observations separate. Promote a pattern into SheepKit after a second caller demonstrates the same need. Link to the maintained implementation so readers can see which helpers exist on their branch.
