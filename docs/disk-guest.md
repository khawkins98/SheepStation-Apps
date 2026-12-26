# Break a rounded tie in SheepDisk

Can you identify the larger file when two rows both say 50%? This exercise
puts SheepDisk beside a file called Sample that is two bytes smaller.
The files carry most of their bytes in opposite forks. Follow Sample
through a change of ranking with the inspector closed.

## Make the test disc

Use a [verified drag-copy suite](../README.md#verify-and-develop) and its
trusted manifest SHA-256. From the Apps root, set `pin` to that digest and
`trial` to a new private directory outside Git. Use a Python environment
with Pillow for the image checks. The [fixture builder](../tests/disk_fixture.py)
uses the same host tools as the suite.

```sh
python3 -c 'from PIL import Image'
mkdir -m 700 "${trial:?Set a new private directory}"
python3 tests/disk_fixture.py out/suite "$trial/Disk.iso" --pin "${pin:?Set the suite manifest digest}"
```

Record the printed fork lengths and image digest. The builder checks both
forks and Finder metadata after packaging. It refuses to overwrite a file.
Use the same image for both appearances. Dates can change a rebuilt image’s
digest.

Follow the [guest setup](regression.md#guest-checks) on separate disposable
Mac OS 9.2.2 clones for Platinum and Onyx. Start at 640 × 480 in 32-bit
colour with no SheepDisk preferences, network or host sharing. Attach
Disk.iso read-only. Copy the **Applications** folder from **Disk Trial**
to an empty spot on the desktop in Finder. Eject the disc. Leave just
SheepDisk and Sample in the copied folder. SheepDisk scans its own folder
on launch.

## Follow Sample through the list

Use a fresh private capture directory per appearance. Save native RGB PNGs
of the guest screen after each action. Wait for the scan to finish, leave
the windows in their default positions and keep the pointer clear of the
list and inspector. Dismiss any reminders obscuring the windows.

| Save as | Action and observation |
| --- | --- |
| `preview.png` | Open the copied SheepDisk. Check for two entries, no skipped items and an inspector preview of SheepDisk. |
| `disk.png` | Press Down. Read SheepDisk’s total and both fork counts in the inspector. |
| `sample.png` | Press Down again. Sample’s total should be two bytes smaller. The long meter switches to Resource. |
| `closed.png` | Press Command-J. Both shares should read 50%. Add each row’s Data and Resource counts to confirm which file is larger. |
| `data.png` | Press Command-F. SheepDisk leads by data bytes. |
| `resource.png` | Press Command-F. Sample moves to the top and stays selected. |
| `both.png` | Press Command-F. SheepDisk leads again. |
| `name.png` | Press Command-T. Sample comes first alphabetically. |
| `size.png` | Press Command-T. SheepDisk comes first by size. |
| `relaunch.png` | Quit and open the same copy. Check that the inspector stays closed and no row is selected. |

Check the active heading and the contrast of the selected row on each pass.
For example, if SheepDisk has 157,100 data bytes and 4,217 resource bytes,
Sample has 4,217 data bytes and 157,098 resource bytes. Use the actual
lengths from your build.

## Check the captures

Set `captures` to one appearance’s directory. Repeat for the other appearance.

```sh
python3 tests/disk_guest.py "${captures:?Set the capture directory}"
shasum -a 256 "$trial/Disk.iso"
```

The [checker](../tests/disk_guest.py) reports each frame’s SHA-256, list
bar lengths in pixels (data then resource, top row first) and inspector
meter lengths. It compares text shapes, selection and fork colours across
frames. It cannot read the numbers or prove which item was launched.
Record your readings, theme, build and result in the [run record](regression.md#per-run-record).
If a frame fails, keep it and check the capture size, occlusion and command
sequence before retrying. Shut down the guest and compare the disc digest
with the one recorded at creation.
