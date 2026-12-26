# Application gallery

These sketches isolate decisions from private Mac OS 9 studies. They show the information to keep together. Use [visual foundations](design-foundations.md) for measurements and the [component catalogue](design-components.md) for available code. See [study notes](design-studies.md) for the experiments behind the choices.

## Compare file sizes

Which file is larger, Draft or Proof? Try answering without changing the
selection. These sketches use the same folder and keep Proof selected.

![Tabs hide sizes. The side pane and inspector show Proof alone. The list column shows Draft at 398 bytes, Proof at 400 and Notes at 102.](figures/file-sizes.svg)

A Details tab costs a trip away from the list. A side pane leaves less room
for long names. An inspector can move out of the way, but like the pane it
shows only one total at a time. The column makes the two-byte difference
visible in one glance.

For [SheepDisk](family.md#sheepdisk), keep exact counts beside the bars.
Save the [fork breakdown](design-components.md#compose-a-reading) for a
closer look at one file. At 640 × 480, close the inspector with Command-J
if it is open. Can you still rank the files and tell which forks count?
See the [SheepDisk trials](design-studies.md#what-the-sheepdisk-trials-showed)
for the cost of letting an inspector overlap the list.

## A document and its inspector

[PressCheck](family.md#print-handoff) keeps removed rows in the list. Its [detached inspector](design-components.md#detached-inspectors) compares the baseline with the current scan.

```text
 PressCheck       [Rescan]  [Save…]      File Info • Proof
                                        Resource fork      Bytes
 File       Data  Resource  Change       Baseline           2,929
 Proof        12     2,929  Resource     Now                2,929
 ZPress                     Removed      Digest changed
 Art:Proof
```

Look at the blank sizes beside ZPress. An empty fork would have a zero. The list still explains what changed with File Info closed. The inspector explains how two copies of Proof can differ despite equal sizes.

## One selection, two contexts

The [PressCheck and PressView study](design-studies.md#keep-the-evidence-when-the-view-changes) tested this change with two files of equal size.

```text
 Ambiguous favorites       PressView favorites
 Proof      Resource       Art:Proof       Resource
 Proof      Resource       Plates:Proof    Resource
```

A name that works inside a folder can fail in a collection. Put the distinguishing path at the point of choice. Try two long paths with the same beginning and check that the difference survives clipping.

## When a full meter needs a warning

```text
 SheepFetch                       Transfer Info
 [####################] 100%      All bytes received
 Verification failed              Check the expected digest
```

In the [SheepFetch trial](design-studies.md#what-the-sheepfetch-trial-added), the bar measures receipt of bytes. The message answers whether the transfer succeeded. Keep the failure visible after motion stops. A second window can show rate history without changing the selected transfer.

## When a second window would get in the way

This proposed compact view takes its cue from the [CueSheet trial](design-studies.md#keep-a-live-instruction-independent-of-the-next-edit), which used a separate monitor. Armed can refer to the live cue. Go stays disabled while playing.

```text
 CueSheet
 Live       House lights down          [Stop]
 Armed      Curtain up                 [Go disabled]
```

Editing the upcoming cue must leave the live instruction visible. Give the live cue its own place in the working window. Closing a palette should never hide the only way to stop playback.

## Keep the last result separate from the next target

The [SheepOverview experiment](sheep-overview.md) lets a person choose an application or one of its documents. This proposed arrangement puts the target near the command.

```text
 Selected 4     Friday Checklist           [Switch]
                Document in PaperDesk
 Page 1, card 3    That document is no longer available.
```

A failure belongs to the previous request. Keep its page and card number visible when selection moves. After a refresh, discard that old address. If the selected document has gone, leave Switch disabled until the user chooses again.

## Choose a classic Mac reference

Pick a window that solves the same problem. These examples from
[Ken’s Mac OS 9 studies](https://github.com/khawkins98/allaboutken-11ty/blob/49611a4589a023c837ef7b864ddd99e4b5f8a3ed/src/site/posts/20261225-what-makes-an-app-feel-like-mac-os-9.njk)
suggest different tests for a sketch.

| Task | Reference | What to check |
| --- | --- | --- |
| Make room for a document | Internet Explorer 5 folded its toolbars. AppleWorks 6 had a floating button bar. | Hide the tools. How many more lines can you read? |
| Reveal transfer details | Transmit 1.6 shortened both file panes to expose details below. | Can you still see the source and destination? |
| Group settings | The Appearance control panel used tabs. | Does a decision on one tab require a value from another? |
| Resume a workspace | Photoshop 7 let people arrange palettes around a canvas. | After a display change, can you reach each tool? |
| Compare export settings | ImageReady 7 showed four versions together. | Can you compare the same detail in each version? |
| Choose a destination | Default Folder used open Finder windows. | Can you reuse the folder someone already found? |

## Try another comparison

- [SheepCommander](design-studies.md#keep-the-two-sides-of-a-comparison-steady) keeps the folders steady when the direction reverses.
- [SheepEdit](design-studies.md#show-exactly-what-typing-will-replace) shows which text a replacement will affect after a focus change.
- [TimeCapsule](design-studies.md#make-the-preview-agree-with-the-action) shows which earlier version will become the next entry.

Return to the [design system](application-design.md).
