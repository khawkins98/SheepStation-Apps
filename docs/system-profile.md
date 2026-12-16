# System Profile media trial

16 December 2026. A private companion CD for disposable, English Mac OS
9.2.2 guests. This trial leaves the shipping Guest Tools disc unchanged.

## Build

Use the pinned Retro68 environment, Python 3, hfsutils and unar. Supply
AppleScript_1.8.3.smi.hqx and CarbonLib_161.sit in a private directory.
Keep the input and destination outside any repository. From this checkout run

```sh
python3 tools/system_profile.py "$ORIGINALS" --check
make profile-tools
python3 tests/system_profile.py "$ORIGINALS"
python3 tools/system_profile.py "$ORIGINALS" "$PRIVATE/SystemProfile.dsk"
```

The first command checks the local archives and both extracted payloads
without Docker or an output image. The builder refuses destinations inside
this Apps checkout. Keep private media out of other repositories as well.

The [manifest](../tools/system-profile.json) pins archive lengths and
SHA-256 digests, extracted filenames and MacBinary digests. Both URLs
are unset. Only an explicit --online invocation with a configured URL can
fetch missing files. The host reuses Depot's direct HTTPS checks. Local
files take precedence and wrong hashes stop setup. Pins identify the lab
copies without proving publisher authenticity. The helper also pins both
fork digests. Changing the origin of identical files needs only a manifest
edit. Changing the release needs new checks and a new build.

The builder extracts only verified inputs into temporary storage. It
preserves the forks, checks MacBinary output and reads back both forks
and Finder type and creator from the fresh HFS volume. Publication uses
a new owner-only file and refuses to replace existing output. No downloads
were exercised. Media and Apple binaries stay private.

## One private disc for apps and system updates

Use **Sheep Workshop** to avoid swapping two discs. If you only need apps,
build [Sheep Apps](setup.md). The regular build needs no Apple archives.

Set ORIGINALS to a folder containing both local archives and PRIVATE_DISC
to a **new** file in an existing private directory outside Git worktrees.
Run from a clean Apps checkout. For 14 apps, use

```sh
export ORIGINALS="/path/to/local-archives"
export PRIVATE_DISC="/path/to/private/Workshop.dsk"
make workshop
python3 tests/system_profile.py "$ORIGINALS" --with-apps standard
```

For the 15-app edition set CLASSIC_SDK to the pinned checkout, choose
another filename, run `make workshop-extended` and test with
`--with-apps extended`. These targets check the input and destination
first and build the normal edition before assembling the private disc.
The optional integration test builds temporary media and exercises
missing inputs, changed archives, unsafe destinations and refusal to overwrite.
Use one build at a time per checkout. A new build can change image timestamps.

Keep the private disc and all runtime files off shared distribution paths.
The final catalog check confirms that the System Updates files have their
own paths and both fork digests match the verified inputs. The guest app
installer receives only the ordinary application list. Neither app
edition includes system updates. Do not copy Workshop into a release.

1. Preserve a stopped clone. If Guest Tools asks for a restart and you
   intend to apply updates in the same sitting, save work and choose
   **Later**. Quit CD apps, select the CD in Finder, press Command-Y
   and wait for both the icon and the host drive selection to clear.
2. Insert the private disc as optical media. Open **Read Me** or run
   **Install Sheep Apps** directly. Quit the installer. The apps are ready.
3. To try the updates open **System Updates → SystemProfile** on the
   same disc, then follow the steps below. The helper is independent of
   Guest Tools. Apple SW Install may ask to quit other applications.
4. After the requested restart use the probes in **System Updates**.
   Run **Verify** again from the disc if desired. Quit the probes and
   installer before ejecting the disc.

One SheepStation trial on an installed 9.2.2 clone ran the four default
first-start tools, installed the 15-app set and applied both runtime
updates. It recorded one guest reset. Identity matched the 1.6.1 build,
AppleScript evaluated 6 times 7 as 42, and all 21 installed files matched
both forks from that disc after shutdown. This measures the steps after
OS installation. It excludes booting the OS installer and installing Mac OS.

## Run on a disposable clone

1. Preserve a stopped pre-installation clone. Insert the image, open
   SystemProfile and check the two versions.
2. Update CarbonLib copies and checks both forks, moves the stock extension
   into System Folder/Sheep Carbon Backup and moves the staged update
   into Extensions. The original and staged replacement must match the
   tested files. Restore reverses these moves and keeps the update in
   System Folder/Sheep Carbon Stage. The moves are separate operations.
   If a move was interrupted, use the recovery instructions below.
3. Choose **Open Installer** (Command-O). SystemProfile checks and opens
   the 1.8.3 self-mounting image, waits for it to mount and verifies the
   original **Apple SW Install** before launching it. In Apple's installer
   review the destination and license. If you agree and wish to proceed,
   choose Recommended Installation and allow the requested restart. Nothing
   in SystemProfile selects a destination, agrees to terms or restarts the Mac.
4. Check the version resources with SystemProfile and the running scripting
   engine with RuntimeLab. For the loaded Carbon build, run Identity on the
   same disc. It compares five relative entry points to [two measured
   builds](carbon-161.md). A classic RuntimeLab connection error of -2821
   occurred with both the old and new libraries. Restore only covers CarbonLib. Use the
   pre-installation clone to reverse the entire trial.

## Handoff to Apple SW Install

Use a trusted private guest without other pending mounts. If **AppleScript
Install** is already present, close its applications and eject the image in
Finder with Command-Y before retrying. The helper requires an absent image
before opening the original, then one locked volume with that name within
900 guest ticks. It stops on enumeration errors, multiple matches or an
unexpected file. This check is specific to the measured English image.

The helper verifies type, creator and both fork digests on the image and
the application inside it. The inner pins come from reading the mounted
application in the guest. They are separate from the MacBinary pins on the
host. A volume name and a lock bit cannot establish provenance or prevent
a concurrent volume substitution. These checks cover the installer program,
not every file on a substituted volume. Stop on any unexpected dialog.

The 640 × 480 trial reached Apple's destination selection. Canceling left
the image mounted. Trying again refused that volume. A test-only build
with a deliberately mismatched inner data-fork digest mounted the image
but refused to launch Apple SW Install. For a repeat, change only that pin
in a disposable source copy and rebuild the private disc.

## Interruption and recovery

Check examines the active CarbonLib, the retained original and the staging
folder. It checks type, creator, version and both fork digests before treating
a file as known. Unknown files or folder collisions block changes. Do not
discard these files or rename them to bypass the check.

If the active file is absent and a verified original remains, **Restore
CarbonLib** moves that original back. Recover before restarting if possible.
Choose **Check** again. A verified staged update can be reused. If recovery
is unavailable, stop and return to the stopped clone. A missing original
on an existing 1.6.1 installation cannot be reconstructed by this tool.

On 16 December, a disposable development build returned immediately after
moving the active file out of Extensions. One test stopped during update
and one during restore. Reopening the helper recovered the first. A cold
boot of a clone of the second reached Finder, where the normal helper
recovered the original. A stopped catalog read confirmed both original
fork hashes in Extensions and both updated hashes in the staging folder.
These were controlled interruptions between moves. Power-loss behavior
during a filesystem write is unmeasured.

On an Onyx guest the helper installed, restored and reapplied 1.6.1 before
Apple's 1.8.3 installer requested one restart. SystemProfile rechecked the
original and active files. RuntimeLab reported AppleScript 1.8.3 and
evaluated 6 times 7 as 42. A cold boot of a clone matched all five 1.6.1
reference values in Identity. No physical Mac or distribution rights were
tested.

## Earlier observations

In a fresh stock v02.28 guest with 256 MiB, the first build updated,
restored and reapplied CarbonLib before Apple's installer ran. One restart
then showed CarbonLib 1.6.1 and AppleScript 1.8.3 on disk. Live OSA returned
42 and both update controls were disabled. This run checked Carbon's
version resource only. The dedicated loaded-build check was exercised
in the earlier separate-order trials. A second build added stock and backup
fork pins. Update and restore passed on a new clone. The restored forks,
type, creator and flags matched stock. The later Onyx run above exercised the combined path with fork checks.

A read-only comparison of stopped guest catalogs against stock found the
same five changed file payloads in the AppleScript-only and combined trials.

- Extensions/AppleScript
- Scripting Additions/Standard Additions
- Apple Extras/AppleScript/Script Editor
- Apple Extras/AppleScript/About AppleScript
- Scripts/Folder Action Scripts/mount/unmount server aliases

The System file's pbar resource 45502 also differed from stock on both
updated guests. Booting and using a system can change other files.
This comparison cannot establish that the installer requires a System
patch or that copying five files reproduces its behavior. Preserve Apple's
installation path. Before automatic setup, assess real hardware, power loss during writes
and permission to distribute.
