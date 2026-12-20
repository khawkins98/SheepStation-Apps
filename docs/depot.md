# Sheep Depot delivery trial

For the [unified disc](updates.md), keep Sheep Update, SheepPkg, Packages and Installed together. Open SheepPkg and choose File > Advanced for the manual controls below. The Software Update shortcut relies on the adjacent SheepPkg. Use only a trusted matching build.

The standalone suite retains the manual utility. SheepPkg lets you choose
a catalog and target, verify a package or install a specific release by hand.
Standalone SheepPkg starts with Installed if present, otherwise the
application folder. The unified Advanced view starts without a target.
Choosing a catalog clears the target. Choose a separate folder for manual
trials. Command-H selects the dedicated Manual Apps folder described below.
Finish one install before starting another and check again after switching
back. Software Update can reject a manually installed release it does not
recognize.

## Manual delivery with SheepFetch

The host fetches approved packages once. SheepFetch copies a release from
read-only optical media. SheepPkg asks the user to install it. No shared
folder, guest network, runtime upgrade or emulator-specific application call
is required. SheepFetch can still use a normal Fetch List or verify a local
file. SheepPkg can open a local catalog directly.

## Try it safely

With SheepFetch 3 or later and the matching SheepPkg, Command-H works even when
the apps live in different folders. The first download creates
`Documents:SheepFetch:Downloads`. Opening a list or verifying a file
does not create it. In SheepPkg, Command-H looks there and creates a
separate `Documents:SheepFetch:Manual Apps` target if the inbox exists.
Check the target before installing. The managed catalog stays in Packages.

Window > Show Transfer Info (Command-J) opens the inspector. On first
launch it opens automatically only if it fits beside the queue. An
explicit Show or Hide choice takes precedence on subsequent launches.

Save in changes the destination for this SheepFetch session, including
after Reload. Cancel leaves it unchanged. To review a custom or older
download, select its folder with Catalog and choose a separate Target
in Advanced. Command-H always returns SheepPkg to the default inbox.
Relaunch SheepFetch to return to its default. If Finder moves or replaces
Downloads, the next attempt clears results tied to the old folder. Files from earlier versions
stay in place, including in Previous or Retained after an upgrade.

Work on a disposable installed Mac OS 9.2.2 volume. Eject the apps disc in Finder.
Use the pinned build environment described in the README.

```sh
make test-depot
python3 tests/depot.py "$PWD/build/trial-depot"
```

The test builds a catalog for two local SheepMonitor packages and retrieves
them through a temporary HTTP server on 127.0.0.1. Only the second command
keeps the result. Select the printed image with its full original filename.

1. With the Mac running and its tray empty, open Mac Settings, Guest Services,
   Insert Depot. Leave SheepDisk access Off. Any app in the guest can read
   the disc. Use only a trusted image.
2. In SheepFetch press Command-H, select version 1 and press Command-R.
   Try again to see the overwrite refusal. Command-V checks the local copy.
   Download version 2 as well. Keep the default Downloads folder.
3. Quit SheepFetch. In SheepPkg press Command-H to review Downloads. Select
   version 1, click Verify, then click Install. Install
   version 2. Check both receipt and rollback version. Click Roll Back and
   check that the installed receipt returns to 1.
4. Quit SheepPkg. Select Sheep Depot in Finder and press Command-Y (Put Away).
   If Guest Services still shows the disc, use Eject Depot to clear it.
   Ejecting from the host alone can leave a stale icon in Finder. Withdrawal
   cannot recall cached bytes, downloaded packages or installed applications.
5. Restart and check the receipt again. Launch SheepMonitor inside
   `Documents:SheepFetch:Manual Apps:SheepMonitor`. The displaced release stays in a Retained folder.

## Using an approved catalog

Use a local JSON array with one object per release. Each object has exactly
five keys. The app and positive integer version must match the SHEEP001
payload. Supply the complete parcel length in bytes, its lowercase SHA-256
hex digest and a direct HTTPS URL on port 443. Obtain the catalog hash through
a separate trusted channel before running the command.

```sh
python3 tools/depot.py catalog.json --pin "$TRUSTED_SHA256" --output "$HOME/Depot"
```

The JSON keys are `app`, `version`, `bytes`, `sha256` and `url`. Keep the
catalog under 64 KiB, at most 32 entries and 14 MiB combined. Each application
has a 4 MiB fork budget. The host rejects redirects, credentials, query strings,
encoded transfers, wrong lengths and mismatched hashes. Test mode only accepts
literal IPv4 loopback. Keep the catalog and download sources under your control.
The resulting filename checks for accidental damage. Neither it nor the
package digest authenticates a publisher. A process inside the guest could
replace the copied package and recalculate its digest. There is no automatic
execution or unattended installation.

## Evidence and bounds, 15 December 2026

On 9.2.2 v02.28, the packaged wrapper rejected a changed byte under the
original filename. The intact image delivered both versions with disk access
off. A second boot of a clone confirmed the version 1 receipt and a working
restored application. The test supplied paths in place of interacting with
the native macOS picker. External HTTPS and physical PowerPC Macs remain
unmeasured.

A separate fixture changed the final byte of version 1 without changing its
length or expected digest. SheepFetch refused publication. The intact second
version succeeded in the same session. Finder showed only the good package.

Disk First Aid verified the 14-app, 15-app, CueSheet and Depot media. During new
image creation, tools/catalog.py clears the obsolete catalog start-block
words only when they repeat the corresponding first extent. It checks
allocation ownership, metadata and both fork digests. This is specific to
the fresh hfsutils layout. Never use it to repair an existing user volume.

The [runtime comparison](runtime-comparison.md) and [Carbon trials](carbon-161.md)
support retaining the stock AppleScript 1.6 and CarbonLib 1.5 baseline. Keep
the newer POSIX syntax in separate scripts. With AppleScript 1.8.3 and
CarbonLib 1.5, ScriptDelta reproduced guest POSIX paths and the shell and
XML-RPC compile failures. The separately linked ViewCheck switched an empty
Data Browser from list to columns and back with zero errors on 1.5. This
does not measure populated tables, sorting or theme compatibility. The
15-app disc was checked with CarbonLib 1.6.1 and AppleScript 1.6. See the later [combined installation trial](shelf.md). Keep all Apple installers and probe media private.

## Phase C trial

On two isolated Mac OS 9.2.2 Onyx guests at 640 by 480, the manager
offered only SheepFetch 3 over the full `6edb693` installation. The manual
inbox showed two Monitor versions. Installing 1, upgrading to 2 and rolling
back left the managed Monitor at 4. A one-byte change failed verification.
Reload kept a custom read-only folder. In version 3 the resulting error -44 means the
destination volume is locked. Version 4 explains a locked destination in words. Choose a writable folder and try again.

After rolling SheepFetch back to 2 and reinstalling 3, both forks of
eight scripts, two downloads, two manual app copies and their two receipts
were unchanged. All fourteen active apps and receipts matched the catalog.
A separate Platinum guest at 1024 by 768 ran the standalone utilities from
read-only media, downloaded the same pair and verified a package. All three
guests used ROM v02.28 with guest-controlled memory and networking off.
See the [version 4 recovery results](regression.md#phase-c-recovery-results) for ejection between transfers. Physical hardware remains untested.

## Changing catalogs safely

In the integrated manager, Advanced starts without a target. Choose Catalog,
then Target and a separate empty practice folder. Selecting another catalog
clears the target again, including through Sources > Local. Cancel leaves
the previous selection alone. Command-H selects the dedicated Manual Apps
folder. Pointing Target at Installed explicitly can still mix the two
workflows. Keep managed releases separate.

SheepFetch 5, SheepArchive 4 and TimeCapsule 3 use catalog identity checks
when work spans multiple event-loop turns. A moved or replaced temporary
file may require manual cleanup. Inspect the folder before retrying.
Creation dates and file IDs cannot distinguish exact volume clones.

SheepFetch 6 keeps the successfully bound URL Access library connected
until process teardown. See the [QEMU comparison](qemu.md) for the exit
failure after choosing a list and transferring data. See the [SheepStation repeat](qemu.md#sheepstation-repeat) for the corresponding guest checks.
