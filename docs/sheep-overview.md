# SheepOverview

SheepOverview lists running applications and, with their cooperation,
individual documents. The owner chooses the document, then SheepOverview
requests foreground access. No screen capture, private window traversal,
patches, network connection or SheepStation service is involved.

In the private PowerPC build, SheepEdit can share the current document's
title. Sharing starts off. **File > Share Title Locally** (Command-K)
lets any local application using these events request that title and
a temporary identifier. No contents, path or selection are sent.
**Stop Sharing Title**, New, Open, Save a Copy and Discard Changes
revoke the identifier on success. A stale card cannot reactivate it,
even after sharing another document with the same title. Revocation
cannot retract titles already received. Refresh to remove cached cards.
Only the separate SheepEditLab target includes sharing. The test disc names
it SheepEdit. The ordinary SheepEdit target omits this feature even when
the lab targets are enabled.

PaperDesk is a second, test-only provider with two fictional titles.
It deliberately omits editing, file I/O and menus. The experiment
does not add either switcher or fixture to the release catalog.

## Build and try it

Use `make doctor` and `make test` from the repository root, then:

```sh
mkdir -p build
docker run --rm --platform linux/amd64 --network=none \
  -v "$PWD:/src:ro" -v "$PWD/build:/src/build" -w /src \
  "$(cat tools/retro68.lock)" sh -ec '
    cmake -S . -B build/overview -DBUILD_OVERVIEW=ON \
      -DCMAKE_TOOLCHAIN_FILE=/Retro68-build/toolchain/powerpc-apple-macos/cmake/retroppc.toolchain.cmake \
      -DCMAKE_BUILD_TYPE=Release
    cmake --build build/overview --target SheepEditLab_APPL PaperDesk_APPL SheepOverview_APPL --parallel 2'
python3 -B tests/window_media.py overview
```

The media helper refuses to overwrite an existing ISO. Use a fresh directory
or move the previous disc aside once detached. Attach
`build/overview/Overview.iso` read-only to a disposable, offline
[QEMU Mac](qemu.md) with `-nic none`.

### SheepEdit

1. Launch SheepEdit from Overview Lab and type one letter and select it. Open
   SheepOverview from the same disc. Check that the editor has an
   application card only. Select the card and press Return.
2. In SheepEdit press Command-K. Return to SheepOverview, press
   Command-R, then select the editor's Untitled document card. Press
   Return and verify the letter, selection and Modified state in SheepEdit.
3. Stop sharing and share again. Return to the old card without refreshing.
   Return should refuse the stale identifier. Refresh twice. The new
   Untitled card should remain unselected and Return should do nothing.
4. Choose the new document explicitly. Undo the edit and start a new
   document. Check that the previous card is refused again and Refresh
   removes it. Quit using Command-Q.

### PaperDesk

1. Open Overview Lab. Launch PaperDesk, switch back to Finder using
   Command-Tab, then open SheepOverview. Expect Finder, PaperDesk,
   Workshop Notes and Friday Checklist. Other running applications may
   appear too.
2. Select by number, click or arrow key. Return, Command-S, Switch or
   double-click requests activation. Previous and Next page through six
   cards at a time. Select Friday Checklist and confirm its title bar
   and page are now in front. Return to SheepOverview, select Workshop
   Notes and repeat.
3. Close Workshop Notes with C. Switch back and retry its old card.
   Expect a refusal. Command-R refreshes the snapshot and leaves Friday
   Checklist available. Choose Finder to test application-only switching.
4. Quit PaperDesk with Q and reopen it in Finder. An old document card
   should refuse even if its title and ID are identical. Refresh, try
   again, then quit both applications with Command-Q. Shut down the guest.

## Protocol and limits

- Up to 128 Process Manager entries are examined, excluding this process,
  background-only processes and non-applications other than Finder.
  On launch and explicit refresh, the first running instance of each
  participating signature (`Pd91`, `ShE1`) is queried. An older SheepEdit
  may decline the event. Its application card remains available. No
  process is launched. Refresh preserves a selected card by process
  serial number and document ID. A missing selection stays empty until
  the user chooses another card.
- Event class `Ov91`, verb `list`, no input. The direct reply has type
  `OvL1`. Its first byte counts up to eight documents. Each record has
  a nonzero big-endian 32-bit ID, one title length byte and 1 to 63
  MacRoman bytes. Control characters, duplicate IDs, truncation and
  trailing bytes invalidate the list. [Codec](../kit/SheepKit/Overview.h)
  and [host checks](../tests/Overview/codec.c).
- Verb `pick` takes a direct `long` descriptor containing an ID.
  PaperDesk checks that the ID still exists, selects that window and
  verifies FrontWindow before echoing the ID. SheepEdit requires the
  current grant, a live document and no navigation dialog. A closed document
  or revoked grant returns -1728. IDs must never be reused within one
  process lifetime. Exhaustion stops new SheepEdit grants until relaunch.
  The client checks the stored process serial number and creator again
  before SetFrontProcess. It never substitutes another window and
  never retries on a missing or unexpected acknowledgement. A failed
  card stays disabled until Refresh so holding Return cannot repeat an
  unconfirmed switch. Other cards remain available.
- Both sends request a reply with a 120-tick timeout and prohibit
  interaction. A delayed or failed reply cannot prove whether the
  provider changed selection. The acknowledgement and foreground
  request are separate operations. Refresh before retrying.
- Our first fixture checked for a raw PSN in the sender address. This
  yielded -1708 in QEMU. Using the Apple Event Manager's
  [event source attribute](https://developer.apple.com/documentation/coreservices/aeeventsource)
  as a short integer allowed local requests. We did not isolate the
  original address representation. Any local process can request these
  fictional titles or the title of a shared SheepEdit document. The
  process signature is a routing hint and provides no authentication.

## Initial PaperDesk trial on 17 December 2026

Two offline QEMU 11.0.2 mac99 G4 clones, 256 MiB, Mac OS 9.2.2 at
640 by 480. Both ran the same corrected read-only disc. The Platinum
guest also ran the first build that refused discovery. After quitting
both programs and ejecting in Finder, we exchanged the disc through
QEMU. Both guests shut down normally. The codec passed host tests with
address and undefined-behavior sanitizers. The full Apps host tests
also passed.

| Check | Platinum | Onyx |
| --- | --- | --- |
| Discover Finder, PaperDesk and both titles | 2 applications and 2 documents | Same |
| Switch Friday Checklist, then Workshop Notes | Both active title bars confirmed | Both confirmed with separate selection checks |
| Close Workshop and try old card | Refused, Refresh retained only Friday | Unmeasured |
| Quit PaperDesk and try old card | Refused even after same-title relaunch, Refresh recovered | Refused after quit |
| Application-only navigation | Finder came forward without document discovery | Finder came forward during rapid input |

Onyx's Kaleidoscope reminder covered the footer until dismissed.
One rapid Onyx sequence sent Refresh, 3 and Command-S and landed in
Finder. The selected card was not captured between those commands.
Separate selection and Return with a visible check succeeded. Do not
drive this by sleep duration alone. The fixture has a blank menu bar,
so use Command-Tab, Q or the close box. Finder uses generic application
icons on this private disc. More than six cards, pointer double-click,
network-event refusal, timeout, SheepStation and physical hardware
remain unmeasured.

## SheepEdit trial on 17 December 2026

A separate offline QEMU 11.0.2 mac99 G4 clone ran Mac OS 9.2.2
Platinum at 640 by 480. Initial discovery showed only SheepEdit's app
card until Command-K. The File menu changed from Share Title Locally to
Stop Sharing Title. In this build, a background FrontWindow check
rejected a valid document switch with -1708. SheepEdit owns exactly one
document, so the corrected provider confirms its live editor model,
current grant, window and dialog state without selecting a window.

On the corrected disc, Finder, PaperDesk and SheepEdit supplied three
application cards and three document cards together. The Untitled card
brought SheepEdit forward with its modified character still selected.
Stopping and restarting sharing invalidated the old card despite the
identical title. It refused activation. Two consecutive refreshes left
Switch disabled and Return kept SheepOverview in front. One rapid key
sequence reached Finder before document selection was confirmed.
Check the highlighted card before sending Return.

The SheepEdit trial did not cover Onyx, SheepStation, hardware, a modal
dialog during a request or a remote sender in a guest.
