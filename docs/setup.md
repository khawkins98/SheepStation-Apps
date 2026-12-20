# Install Sheep Apps

Use a disposable installed Mac OS 9.2.2 volume. This private trial installs
ordinary PowerPC applications. It needs no shared folder, network connection,
Guest Tools, CodeWarrior or system update. The installer does not change the
System Folder, choose a startup disk or restart the computer.

## On the host

Start with the [build prerequisites](../README.md#build-and-test). From a clean checkout run

```sh
make setup
python3 tests/suite.py out/setup --negative
```

The standard image is `out/setup/Suite.dsk`. It includes 14 apps, three
rehearsal clips and two practice releases of SheepMonitor. For PressView
and the SDK license, [install Swift and prepare the pinned Classic SDK](start-here.md#add-pressview).

```sh
CLASSIC_SDK=/path/to/classic-sdk make setup-extended
python3 tests/suite.py out/setup-extended --negative
```

Use the resulting `out/setup-extended/Suite.dsk` instead. Keep the two
output directories separate. The original drag-copy discs from `make suite`
and `make extended` remain available. No Apple installer or OS image is
included.

For a transferred build, obtain the manifest SHA-256 independently from
the builder. Pass it to `python3 tests/suite.py out/setup --pin "$SHA256"`.
Checking an untrusted disc against its own hashes cannot establish who
made it. Never run an untrusted installer.

## In Mac OS 9

1. Start the installed Mac. Eject any previous disc. Insert the chosen
   Suite.dsk as read-only optical media and open **Sheep Apps**.
2. Open **Install Sheep Apps**. The first destination is the startup
   volume. **Choose** (Command-D) selects a different parent folder.
   Choose an ordinary writable location with room for the entire suite.
3. Choose **Install** (Command-I). The installer creates **Sheep
   Applications** inside the selected parent. **Stop** or Escape cancels.
   A destination already containing that name is left alone. Select a
   different parent to install a second copy.
4. Choose **Verify** (Command-V) to recheck the expected files. Select
   **Sheep Applications** or its parent. Setup recognizes an existing
   copy and turns off Install. Choose another parent for a second copy.
   The empty **Installed** folder is required for package management.
   Additional files, settings and installed packages are outside this check.
5. Choose **Show in Finder** (Command-R) after success. Quit the installer
   before ejecting the disc. Use the installed apps from the writable disk.
   To verify later, insert the same edition again and follow step 4.
6. In **SheepPkg**, the fresh copy offers the two practice packages in
   **Vault** and targets **Installed**. Quit any running SheepMonitor.
   Verify the first release, install it, select release 2, install again
   and press Command-B to try rollback. The standalone SheepMonitor in
   Sheep Applications stays separate. Once a **Packages** download
   catalog exists, it takes precedence. See [Depot](depot.md).
7. Open **Player → CueSheet** or start with the [family guide](family.md#first-use).
   Keep Player with Cues and keep TimeCapsule with Vault.

## Small desktops

The installer, SheepFetch, SheepPkg, TimeCapsule and both SheepMonitor
releases fit a 640 × 480 desktop. The package windows use narrower
columns and SheepMonitor shows ten rows in its compact view. The
Kaleidoscope shareware reminder can float above the bottom instructions.
Use 800 × 600 or larger for the full suite. Other apps can extend beyond
a small screen.

The compact guest trial covered Platinum and Onyx, SheepPkg version 1,
version 2 and rollback, then TimeCapsule Stage, quit, reopen and Recover.
The latter committed version 2. SheepFetch correctly requested the missing
Depot disc. Use Command-Y on the selected CD in Finder after quitting its
applications. Wait for the icon and the host drive selection to clear before
inserting a different disc.

## What happens on failure

The host generates an explicit file list from MacBinary exports of the
fresh HFS volume. Both fork lengths and SHA-256 values, file type and
creator travel in the installer. The guest copies into a temporary sibling
folder, compares each copy to the source, then rereads the destination
against the compiled list and checks application bundle flags. Only a
completed tree is renamed to **Sheep Applications**. Setup rechecks the
folder and file identities, modification times, fork lengths and required
Finder fields after the final copy. This catches ordinary Finder moves
between event turns. It is not a filesystem lock or a guarantee against
concurrent edits with identical lengths and timestamps.

If a check fails, keep the original disc and installed copy for diagnosis.
Check the indicated filename, parent and disc edition. A fresh install
beside an existing one is safer than overwriting documents. Cancellation
tries to remove the staging files created during this attempt. Removal
of a nonempty directory can fail. A power loss, a moved file or an
interrupted write can leave a **Sheep Setup** folder. Inspect it in
Finder before removing anything. Do not edit the staged copy during setup.
There is no automatic replacement, uninstall or crash recovery.

The installer shares SheepPkg's package artwork with a separate Finder
signature. The CD also stores small and large custom icons in the installer
so Finder can display the package before it has a Desktop database entry.
The builder exports the installer again and checks all six icon resources
against their registered versions. The installed apps have their own
Finder resources.

## Repeating the trial

On disposable disks test Escape during copying, retry, duplicate refusal,
Verify after renaming one application, restoration of the original name,
and Show in Finder. A useful negative control is a one-byte resource-fork
change on a private copy of the disc while leaving the compiled installer
intact. Require a verification error and check the parent in Finder for
leftovers. Never modify a source fixture. Coverage so far includes
SheepStation 9.2.2 with Platinum and Kaleidoscope Onyx. Physical PowerPC
hardware remains unmeasured.

## Changes during setup

On a disposable development build, pause immediately after creating the
first temporary file. Rename it in the same folder and put a marked file
at its exact former name. Resume copying. Require setup to stop, preserve
the marked file byte for byte and identify the unfinished folder. Repeat
with a same-named replacement Player folder just before publication. Leave a
different file in that folder. Both tests must allow a new installation
without reusing the abandoned tree. Test only on an owned disposable disk.

Both cases stopped on the 9.2.2 guest. A stopped-disk catalog check found
the unrelated files and all 19 standard payload files matched the original
disc after retry. Escape during a normal copy left no staging folder.
