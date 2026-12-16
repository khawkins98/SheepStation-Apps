# Shelf and the proposed system profile

15 December 2026. Shelf is a read-only, standalone PowerPC experiment
for the software center. The 42 sample rows use 14 actual applications'
Finder icons. Names of variants, download sizes and release numbers are
synthetic. Nothing is installed. No Apple runtime is included.

## Reproduce

From the apps checkout with the usual pinned toolchain and hfsutils, run

```sh
make suite
bash buildprobe
bash buildcarbon
python3 tools/shelf.py
```

Insert `build/Shelf.dsk` as optical media into an isolated Mac OS 9.2.2
guest. Open Identity and record all five offsets before pressing Return.
Check the engine and POSIX path result in ScriptDelta. Quit, then open
Shelf. Keep it alongside the 14 applications for icon lookup.

- Confirm 14 icons, all four headers and a first row of CueSheet. Use Down
  twice from SheepArchive. The detail panel should show SheepArchive Update.
- Press S once and again. The first download changes from 45 KB to 2007 KB.
  The selected release remains 1963 KB, even when scrolled out of view.
  N, C and R sort by name, category and release. Repeat to reverse.
- Click a header, select a long name, page down using the scroll bar,
  narrow the window, widen it and check redraw. Q quits.
- Check normal guest shutdown and system error transitions as well as
  screenshots. An application can quit unexpectedly without leaving a
  lasting system error code.

## Implementation notes

The test uses the dedicated Carbon SIZE resource. On the first stock
attempt Shelf quit with type 3. A separate instrumented copy stopped with
type 7 at selection. Both copies were retired. Initializing the versioned
callback table, using Carbon's UPP constructors and returning the correct
unsupported-property error together resolved the failure. These changes
were tested together, so no single cause is established.

Keep this ABI-specific code in the probe. For a reusable SheepKit control,
separate selection identity from visible row number, own and release
callback descriptors per control, expose sort state and bring the selection
back into view after keyboard sorting. Confirm contrast under dark schemes
before adopting a native list for every application.

## Results on Mac OS 9.2.2

The final probe disc had SHA-256
`7e23632dc79cc317d74017d660f68f920d99a2834987c1f5ccb2672f220a4886`.
The guests ran v02.28 with 256 MiB, guest-controlled virtual memory,
networking off and no shared folder. All writes targeted disposable copies.

The five Platinum trials used the same Shelf binary. Each showed 14
icons, moved selection twice, sorted by size from 45 KB upward and
reversed to 2007 KB first. All five ended with normal shutdown and only
the expected system error initialization transitions. A clean rebuild
matched all 21 application data and resource fork pairs.

| AppleScript | CarbonLib | Configuration |
| --- | --- | --- |
| 1.6 | 1.5 | Stock control |
| 1.8.3 | 1.5 | Script update alone |
| 1.6 | 1.6.1 | Direct Carbon update from stock |
| 1.8.3 | 1.6.1 | AppleScript first, Carbon second |
| 1.8.3 | 1.6.1 | Carbon first, AppleScript second |

The first combined test started from the lab's installed AppleScript 1.8.3
system, then replaced CarbonLib in Extensions with the fork-preserving
1.6.1 copy in Finder and shut down. Finder warned about replacing a newer
file because the staged copy had lost its original date. Do not select
an update by its date or by the Carbon Gestalt response alone. On cold
boot the five entry point differences from DragWindow were 956, 1608,
12020, 658640 and 252324, matching the [1.6.1 reference](carbon-161.md).
ScriptDelta identified AppleScript 1.8.3 and evaluated a guest POSIX path.

On the combined system ScriptDeck opened the existing FolderReport.scpt
and ran it through SheepShell. It counted three files including the script,
196150 data bytes, 1555 resource bytes and zero unknown sizes. The existing
Guest Tools version 7 wizard opened and Cancel returned to Finder. No Guest
Tools component was installed during that check.

For the reverse order, clone the powered-down Carbon-only system. Run
AppleScript 1.8.3 Recommended Installation with license approval, allow the
installer to restart the guest and verify both runtime versions. On this
run the live scripting engine returned 42. ScriptDeck compiled a fresh
FolderReport.scpt and SheepShell returned the same three files, 196150
data bytes, 1555 resource bytes and zero unknown sizes. The next cold boot
matched all five CarbonLib 1.6.1 offsets above and the same ScriptDelta
POSIX path result. Guest Tools version 7 also opened and cancelled cleanly.
The matched outcomes give no reason to require a
particular order. Both trials involved manual steps.

With stock AppleScript 1.6 and CarbonLib 1.5 under Kaleidoscope Onyx, the
headers and scroll bars inherited the scheme. Inactive headings had poor
contrast and selected text disappeared on black. The final detail panel
kept all four values readable after clicking and narrowing the window.
The native highlight and headings still need work.

Do not turn this into an automatic setup step yet. Test the combined
configuration under Onyx, an interrupted
update, restore, repeat setup and the actual component installation before
changing defaults. The original software archives remain private. Neither
physical Macs nor performance differences were measured.

See the [private System Profile media trial](system-profile.md) for the one-restart follow-up.
