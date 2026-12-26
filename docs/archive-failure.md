# Check that a damaged archive leaves the target empty

Restore a damaged practice release first. Check that the target stays
empty, then restore the intact copy to the same folder. After shutdown,
compare each restored fork with the original build.

## Prepare the two archives

Start with a [verified drag-copy suite](../README.md#verify-and-develop).
From the Apps root, set `pin` to its trusted manifest SHA-256 and `trial`
to a new private directory outside Git.

```sh
mkdir -m 700 "${trial:?Set a new private directory}"
python3 -B tests/archive_fixture.py out/suite "$trial/Archive.iso" --pin "${pin:?Set the suite manifest digest}"
```

Record the image digest and the two printed SheepMonitor digests in
data, resource order. The builder packages the practice SheepMonitor
as Good.shp and flips one bit in the stored checksum for Bad.shp. Both
archives have the same size and payload.

## Try both restores

Use the [guest setup](regression.md#guest-checks) on separate disposable
Platinum and Onyx clones. Attach the same Archive.iso read-only. Copy
Applications from Archive Trial to the desktop and eject the disc. Open
SheepArchive from that copy. Hide File Information with Command-J.

1. Select Bad.shp. Press Command-V. Look for **Mismatch** and a checksum
   warning.
2. Press Command-R. Create and choose an empty folder called `restored`
   on the desktop. Expect another mismatch. Use Command-O to inspect
   `restored` as the source. Require a complete listing with zero files.
   Check the folder in Finder for leftover files or subfolders before
   returning to SheepArchive. Stop if anything appeared.
3. Use Command-O to return to the copied Applications folder. Select
   Good.shp, press Command-V and check for **Verified**. Confirm the
   target is still `restored`. Press Command-R and check for **Restored**.
4. Press Command-R again. Check for “Name in use. Nothing replaced.”
   Quit and shut down the guest normally. Record the observed results
   and confirm the emulator has exited.

## Compare the restored forks

Use only your own stopped private HFS+ clone. Keep it unmounted. Set
`disk` to the raw guest image and `diagnostics` to the trusted SheepStation
directory `SheepShaver/tools/diagnostics`. The reader uses the modules
`ns_hfs_vm_off_delta.py` and `ns_hfs_disk_receipt.py` from SheepStation revision
`48d0daea7f97e2fa59265537356f2f5089b44d2c`. It also requires `lsof`. Use a 512-byte block
Apple partition map startup image with a blessed System Folder. The
diagnostics support a limited set of HFS+ layouts. If the reader rejects
the layout, record the comparison as unmeasured and preserve the image.

```sh
PYTHONPATH="${diagnostics:?Set the diagnostics directory}" python3 -B tests/guest_forks.py \
  "${disk:?Set the stopped clone path}" '/Desktop Folder/restored/SheepMonitor'
```

Compare both SHA-256 values with the fixture builder’s output. Check
type `APPL`, creator `MnL1` and Finder flags `2000` for this practice
release. Record both lengths and digests with the [run record](regression.md#per-run-record).
The script prints the file identity for each exact catalog path you
supply. It does not decide whether the values match your reference.
If the volume is unclean or the forks need overflow extents, preserve the
evidence and report the comparison as unmeasured.
