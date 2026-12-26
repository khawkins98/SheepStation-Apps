# Check SheepFetch across two desktop sizes

Use one disposable Mac OS 9.2.2 guest to check that Transfer Info remembers
an explicit Show or Hide, but gives up an old position when the screen shrinks.
You operate the guest. The [checker](../tests/fetch_guest.py) reads saved
PNGs offline and reports the first unexpected frame.

## Prepare a clean run

Use a fresh private capture directory outside Git and a Python environment
with Pillow. Run `python3 -c 'from PIL import Image'` before starting.
Follow the [guest setup](regression.md#guest-checks) with networking and
sharing off. Use a separate clone and capture directory for each appearance
(Platinum or Onyx). Start with one 32-bit display and no SheepFetch
preferences. Copy the verified suite in Finder and eject the
disc before launching. If it returns on reboot, eject it again.

Keep the same writable clone throughout each run. Leave the queue empty,
the document in its initial position and other windows behind it. Save the guest
framebuffer at native size as RGB PNG. Let the display settle, close menus
and park the pointer away from the palettes. Keep failed attempts separately.

On Onyx, a Kaleidoscope reminder can cover the graph at the bottom left
even when the Rate Meter title is visible. Dismiss the reminder before
starting. If it covers the graph, save the obstructed frame separately.
Dismiss the reminder and recapture `both.png` with Rate Meter still open.

## Capture each step

Save each file after the action in its row. Relaunch means quit SheepFetch
and open the same installed copy again. Before each resolution change,
quit and shut down from Finder. Restart at the indicated size.

| Save as | Action |
| --- | --- |
| `fresh.png` | At 640 × 480 open SheepFetch. Read Status and the instructions. |
| `show.png` | Press Command-J. Check that Stop is still visible. |
| `reopen.png` | Relaunch. |
| `both.png` | Press Command-M to show Rate Meter. |
| `activated.png` | Hide Rate Meter with Command-M. Switch to Finder, then back to SheepFetch. Check Window offers Hide Transfer Info and Show Rate Meter. |
| `closed.png` | Click the Transfer Info close box. Confirm the whole queue is visible. |
| `wideHidden.png` | Restart at 1024 × 768 and open SheepFetch. |
| `wideShow.png` | Press Command-J. |
| `wideMoved.png` | Drag Transfer Info down near the bottom right, clear of the queue and Control Strip. Aim for the top left of its blue heading at x = 760 and y = 450. |
| `wideRestored.png` | Relaunch and leave the palette where it opens. |
| `shrunk.png` | Restart at 640 × 480 and open SheepFetch. Check that you can reach the palette title bar. |

## Read the result

From the Apps root, set `captures` to the private directory and run

```sh
python3 tests/fetch_guest.py "${captures:?Set the capture directory}"
```

A successful run prints eleven JSON records with image hashes, desktop sizes,
Transfer Info content origins and Rate Meter visibility. A null origin means
the checker found no visible Transfer Info heading. The moved and restored
origins should match exactly. The last origin should match the first Show.

If the checker stops, check that “Open a trusted source” is visible in the
[queue](../apps/SheepFetch/Fetch.c). When Transfer Info is open, keep its
[heading and white body](../apps/SheepFetch/Views.h) unobscured. On the wide
desktop, the [placement limits](../kit/SheepKit/PaletteLayout.h) allow a
moved content origin from x = 750 to 768 and y = 400 to 490 for this test.

A changed drawing, occlusion or scaled capture can also cause failure.
Inspect the named frame before diagnosing a regression.
Check the appearance visually. The checker measures app content and cannot
identify the theme, confirm a relaunch or judge legibility. Record those observations
and the verified build in the [run record](regression.md#per-run-record).
Shut down and recheck the disc digest.

Use the [independent guest cases](regression.md#sheepfetch-palette-restoration)
for fresh defaults on a wide desktop and unrelated preferences.
