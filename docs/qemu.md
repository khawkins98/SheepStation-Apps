# QEMU acceptance run

Use this as the second emulator check after the SheepStation pass. This is
a manual guest journey with a repeatable, read-only host check. Keep media
and screenshots outside the repositories. Never mount a guest disk on the host.

## Preparation

Build the managed disc following [Software Update](updates.md). Preserve its
updates/catalog.json and sibling packages from that exact build. Use a stopped,
disposable, writable clone of a PowerPC 9.2.2 installation with a clean Desktop
destination and no previous suite. Use a fresh private directory and the
maintainer host's shared boot admission when applicable. The following
example assumes system.dsk and updates.iso are private copies there. The
latter is the unmodified Sheep Updates.dsk with a different filename.

```sh
"$ENGINE/SheepShaver/tools/ns-boot-lock.sh" shared --purpose 'Apps acceptance' -- \
  qemu-system-ppc -M mac99 -cpu G4 -m 256 -g 1024x768x32 -boot c \
  -drive file=system.dsk,format=raw,media=disk \
  -drive file=updates.iso,format=raw,media=cdrom,readonly=on \
  -audiodev wav,id=sound,path=output.wav -device usb-audio,audiodev=sound \
  -nic user,model=sungem,restrict=on
```

On a personal host without the lock wrapper start with qemu-system-ppc.
Use an unused output filename. The guest can override the requested display.
Record actual resolution, appearance and QEMU version. Choose the USB
sound output if necessary. A progress indicator alone does not prove audio.

## Steps on the disposable Mac

1. Drag the Sheep Updates folder to Desktop. Eject the disc. Run Sheep
   Update, check, confirm all 14 offers start unchecked, select all with
   Space and Down, and install with Command-I. Check again for zero offers.
2. Run [the local controls](compatibility.md) in SheepShell, SheepDisk,
   SheepEdit and SheepMonitor. Record which build and guest you used.
3. In WaveDeck press Command-G then Space. Allow the four-second clip to
   finish. In CueSheet press Command-G once. Check Bell.wav plays and
   the next row becomes armed. In ScriptDeck press Command-N then
   Command-R. Inspect the rehearsal result.
4. In TimeCapsule press 1 and Command-I, then 2 and Command-S. Quit and
   relaunch. Command-R should recover version 2. In PressCheck choose
   Desktop's Sheep Updates folder, let the scan finish, then Command-B
   and Command-R. Save the unchanged report on Desktop under its default
   name. Open it in PressView and compare counts. In Scout filter by sc
   in its own folder and inspect the application's two fork sizes.
5. In SheepCommander leave the left pane in its own folder. Choose a new
   Desktop folder named testing on the right, Tab back to the left, select
   SheepCommander and press Command-K then Command-V. In SheepArchive
   confirm the managed folder refuses packing. Choose testing as source,
   pack and verify. Restore to a new Desktop folder called restored and
   repeat to confirm collision refusal.
6. Shut down from the guest. Wait for QEMU to exit. From Apps, use the
   matching trusted build and the engine's read-only HFS reader.

```sh
PYTHONPATH="$ENGINE/SheepShaver/tools" python3 -B tests/qemu_acceptance.py \
  "$RUN/system.dsk" build/update-trial/updates/catalog.json \
  --workflows --audio "$RUN/output.wav"
```

The basic check matches both forks and receipts for all 14 current offers.
The workflow check expects the specific paths above. Audio requires NumPy
and checks for separate dominant 330 and 550 Hz channels in at least two
one-second windows. This identifies the generated tone pair, not fidelity
or continuous real-time playback. Preserve the original recording. QEMU
11.0.2 left the RIFF and data lengths at zero in this run.

## Observations on 16 December 2026

QEMU 11.0.2, mac99 G4, 256 MiB, Mac OS 9.2.2 Platinum at 640 by 480.
Installed the 14 offers from Apps 9851f83 into an existing lab system with
no suite at the destination. The read-only check matched all releases,
the copy and restored file, both practice receipts, the rehearsal file and
91 unchanged manifest entries. The script returned 573 bytes and PressView
reported 91 items. WaveDeck produced separate stereo peaks. CueSheet's bell
produced 523 and 784 Hz peaks. See the [earlier Onyx trial](compatibility.md)
for the four local controls. Physical Macs remain unmeasured.

## Isolated SheepFetch network check

Use a fresh clone with no prior downloads. From Apps, create the read-only
list disc with `python3 -B tests/qemu_fetch.py --disc "$RUN/journey.iso"`.
For this pass replace the example network option above with the following
single argument pair, using a trusted absolute checkout path without spaces.

```sh
-nic "user,model=sungem,restrict=on,guestfwd=tcp:10.0.2.100:80-cmd:$(command -v python3) $PWD/tests/qemu_fetch.py --serve"
```

QEMU invokes a fixed helper once per request. It serves 36 fixed bytes
without reading a guest-supplied filename. No external website or host
directory is needed. Use Ethernet with DHCP. After the suite installation,
eject Updates in Finder and insert journey.iso read-only. In SheepFetch
choose Open List (Command-O), Web Trial, Fetch List. Use the default
Documents download folder.

1. Download Greeting with Command-R, then verify it locally with Command-V.
2. Select Damaged, download and confirm the digest mismatch. Quit and check
   that Finder returns without a system error.
3. Relaunch, explicitly reopen the list, select Stall and download. The
   helper holds the connection open for 23 seconds after sending the bytes.
   Expect timeout with no publication. Quit and check for a clean return.
4. Shut down and add --network to the offline check. The disk evidence covers
   the saved bytes and absence of failed files. Record both error messages
   and both quits independently.

The first trial used persistent TCP forwarding. The guest received 36 bytes
but stayed in the downloading state. Switching to per-request forwarding
allowed normal completion. On two fresh clones we compared the original
SheepFetch with a build that left its one URLAccessLib connection to process
teardown. Both quit normally with an automatically loaded list. After
Command-O and a bad digest, and again after Command-O and a timeout,
the original produced a type 10 error on quit. The second build returned
to Finder both times. Both stopped disks passed the payload checks.
This is evidence for the lifetime change on this configuration. It does
not establish which code within the runtime caused the error.

## Revised package confirmation

A second fresh Platinum suite installation used SheepFetch 6, SheepDisk 3
and SheepShell 3. The other 11 current package digests were unchanged.
Using the helper above and the installed SheepFetch, Greeting downloaded
and passed local verification, Damaged produced a checksum mismatch and
Stall timed out. Both explicit-list quits returned to Finder. After
shutdown the basic and network checks passed. The longer workflow and
audio run above used the earlier catalog. Keep both catalogs with their
own disks. Internet interoperability and physical hardware remain unmeasured.

## SheepStation repeat

On 16 December 2026 the SheepStation engine at fcf7e20c ran the same
managed packages on a disposable installed Mac OS 9.2.2 ATA clone, ROM
v02.28, 256 MiB, VM on under guest policy, 640 by 480 Onyx. Shared
Folders were disconnected. This exercised the engine directly through
the lab slot runner. The wrapper's first-run media picker is a separate test.

- From Apps 9851f83, replace Packages and SheepPkg together on the clone.
  The only offers were SheepDisk 3, SheepShell 3 and SheepFetch 6.
  After installation, recheck offered none. Both forks and receipts
  matched for 14 current and three previous releases. Both forks of
  14 workspace files matched the pre-upgrade disk.
- With a private empty station inbox and networking off, the station
  command reported disabled service. Granting info allowed a query
  and still blocked export. With info+export the two-row report counted
  142,399 data and 3,771 resource bytes. After withdrawal, another export
  was refused and the host file digest stayed unchanged.
- For HTTP, use another clone with GMAC enabled and the explicit
  `ether slirp` preference. Confirm the active backend in the boot log.
  An adapter with the backend off timed out before reaching the fixture.
  The working run used a loopback-only server via 10.0.2.2, with the
  same three rows, payload and 23-second stall as the QEMU trial.
  Use Open List each time. Verify Greeting, reject Damaged and quit.
  Relaunch and quit after Stall times out. Relaunch again, cancel Stall
  with Escape, verify Greeting locally and quit. All three quits returned
  to Finder. The stopped disk retained both forks of 129 existing files
  under Installed, Packages and the two document workspaces. Only Greeting
  was added in those locations. The network checker passed.

These results cover the revised build on SheepStation. The type 10
comparison between old and new builds was performed on QEMU only.
