# Where did my disk space go?

Use the [suite installation](../README.md) or the separate test disc below. These programs use the guest File Manager. They do not need a host share or an emulator service.

1. Open SheepShell. Drag one folder from Finder onto its window. This changes the working folder and starts `du -h`. The Usage button scans again. Press Escape or Command-period to stop. Command-D asks Finder to reveal the largest measured file from the scan. Use a completed scan for a full comparison.
2. Drag the same folder onto SheepDisk. The list groups sizes by immediate child, including empty files. The longest bar marks the largest item and Share measures the fraction of folder bytes. Click Name or the bar heading to sort. The heading identifies Both forks, Data fork or Resource fork as you cycle with Command-F. Click a folder triangle or press Return on a selected folder to descend. Left returns to the parent with that folder selected. Command-M switches between the list and treemap. Command-F switches between both forks, data only and resources only. Command-E reveals a selection. Command-S exports the current view and scan status.
3. With SheepShell running, press Command-T in ScriptDeck to compile TreeReport.scpt in Documents:ScriptDeck. Choose it, then use Command-R and select the folder. Command-S saves the result. Reopen the compiled script to repeat the query on another folder. Command-F still generates the original direct-child FolderReport.scpt. Existing files are preserved.

The two AppleScript operations have different contracts. For a known folder, the following returns a text summary with exact decimal byte counts, avoiding 32-bit AppleScript integer overflow.

```applescript
set targetFolder to choose folder
tell application "SheepShell"
    return tree report targetFolder
end tell
```

See [Disk investigations](investigations.md) for the direct map handoff, saved snapshots, scripting and comparisons.

## Floating inspector

Use Window > Show Inspector (Command-J) to see the selected item's share of its folder. Blue shows data, orange shows resources and gray represents the other items. The two meters compare each fork to the same fork in the folder. Both forks stay visible when Command-F changes the list. Before selection, the inspector previews the largest item in the current view. Reveal still requires a selection.

Drag the inspector by its title. Arrow keys and typing still act on the list. The close box or Command-J hides the inspector. It starts beside the list at 800 x 600 and larger. At 640 x 480 it opens over the list by default. Dragging, closing or toggling the inspector saves its location and visibility in the System Folder’s Preferences folder when writable. Changing screen resolution resets the position and keeps the saved visibility.

## Interpretation

Compare logical bytes to the parenthesized byte count in Finder Get Info. Allocation blocks can make the on-disk number much larger. Alias files contribute their own bytes. The scanner never follows the target. A large resource fork can make an apparently small file dominate the map.

Both interactive scanners process up to 32 catalog calls per batch. A single slow File Manager call can still block. The root consumes one of 32,768 slots and one of 64 directory frames. Limit, cancellation, unreadable directories and negative or saturated fork lengths prevent a complete result. Unknown counts refer to files. Independently known fork bytes still contribute to the subtotal. Partial counts are lower bounds for a stable directory. There is no filesystem snapshot during a scan.

Apple Events and filtered commands reply synchronously. The original folder report still caps the direct list at 256. Shell list and find retain their previous limits. Names are MacRoman and paths use colons. A folder drop into SheepShell also requires a working-directory path that fits its path buffer.

## Reproduce the test

Build with `make suite`, then run `python3 tests/usage-media.py --over-depth`. Use the printed expected counts and digest for that run. Present build/Survey.dsk as read-only optical media to a disposable offline Mac OS 9.2.2 guest. In Finder copy Tools, Survey and Too deep to an empty location on the writable desktop. Eject the disc. Use only these copies for this test. Never include diagnostic media in a release.

The [fixture generator](../tests/usage-media.py) sums the lengths of its inputs, including the two forks of SheepMonitor. It creates 320 variable-length samples ten levels down, duplicate Read me names, Ink/Proof, a flagged unresolved alias and an inert resource-heavy file named Swatches. It does not exercise a live alias chain. Too deep is a separate 66-level tree that should stop at the scanner's directory bound. Check Finder Info on Survey, cancel and retry scans, inspect the Resource view, reveal Swatches, then create and reopen the saved script from Finder and verify that it waits for Run.

The [host tests](../tests/usage.c) add 64-bit totals, a saturated data length with known resource bytes, simulated read failure, the exact node boundary and one entry beyond. Run `make test` for these or `make regression` for two clean builds as well.

## Historical candidate identity and evidence

15 December 2026. Apps revision `2ebf9c88f6a051284a4b68fb673a8c1f6cda5643` passed two clean default builds. The private test disc was assembled during development. A separate clean checkout at that revision reproduced the application forks and Finder metadata of all 14 default apps in the staging build, including the three tested tools and the SheepMonitor fixture. The guest tests used the diagnostic layout, with the three tools in Tools and the test folders beside it. They do not establish end-to-end testing of every program on the default distribution disc.

| Artifact | SHA-256 |
| --- | --- |
| Tested Survey CD | `a61461c305c0610ea0832570744833add0720cea6a3bb601d30777a746173d3c` |
| Clean 14-app Suite.dsk | `022a1f4cfd175f2412118c0c42364399c9955a4636474bb3610a0522e2f044fe` |
| Clean suite manifest | `e16e147db70c0b9ea86784bdf9b25b23ac1153e0f9220e85acc7b3b01595ccf8` |

The initial Platinum experiment saved and reopened the report through ScriptDeck but Finder could not locate its creator. Generated scripts now use ScriptDeck's creator and bundled application and document references. Opening selects a script without executing it. Previously created scripts retain their original metadata and can still be chosen from ScriptDeck.

## Observed results

SheepStation, Mac OS 9.2.2, ROM v02.28, 256 MiB. Both guests ran from independent writable clones with networking off and no Unix volume. The diagnostic disc was ejected before launching the tools. Both runs shut down normally. The local Survey evidence folder contains the captures, input hashes and logs.

| Check | Platinum | Onyx |
| --- | --- | --- |
| Finder drop into SheepShell and SheepDisk | Both accepted | Both accepted |
| Recursive totals in both apps and ScriptDeck | 336 items, 127,079 data and 134,008 resource bytes | Same |
| Finder Get Info | 261,087 logical bytes, 1.4 MB on disk in the first trial | 261,087 logical bytes, 1.4 MB on disk |
| Shell cancellation | Stopped after 32 entries | Stopped after 16 entries |
| Map cancellation | Stopped after 16 entries | Stopped after 128 entries |
| Retry and largest item | Full totals, Finder selected Swatches | Same |
| Too deep in SheepDisk | Partial, 32 entries, one skipped | Same |
| Finder opened TreeReport.scpt after quit | Selected and idle, Run succeeded and result saved | Same, second launch and rerun also matched |

The different cancellation points reflect input timing. They are not latency measurements. Onyx also returned six immediate children, 76,034 data bytes, 134,008 resource bytes and zero unknowns from the original FolderReport.scpt. The two operations intentionally answer different questions.

Physical Macs, slow network volumes, live alias loops and denied access on real disks remain unmeasured. That candidate used separate drops. The subsequent map command transfers the measured tree. Host-disk discovery and Apple menu installation are still outside this workflow.
