# SheepStation Software Update

The update-disc build has one package manager and two entry points. Open **SheepPkg** for Discover or **Sheep Update** for the classic Software Update control panel. Sheep Update is a small launcher that exits after asking the matching sibling SheepPkg to show its panel. Keep both files together. The standard suite still builds the standalone [manual package utility](depot.md) separately.

For the Command-H handoff, use **SheepFetch 3 or later** with the matching SheepPkg.
Refresh the manager as well as Packages before upgrading. The [manual inbox](depot.md#try-it-safely)
lives under Documents. Its downloads never become managed update offers
through Command-H. A successful integrity check alone cannot establish
who supplied the file. Verify the source before choosing Install.


## Open from Control Panels

On a disposable Mac, copy the complete Sheep Updates folder to the writable startup disk. Open SheepPkg and choose **Set Up…** or choose **File > Set Up Shortcut…** from Software Update. Review the destination, then click **Add Shortcut**. Only this button creates the Finder alias. The Apple menu now has **Control Panels > SheepStation Update**. Remove just that alias to undo the change.

Setup checks that the sibling launcher has the expected Finder identity. It creates a temporary alias with the sheep icons, checks that the alias resolves to that launcher, then renames it. A matching name already in Control Panels stops setup. Inspect that item yourself before moving it. Setup leaves Apple's Software Update in place. If you prefer a manual shortcut, make a Finder alias of Sheep Update with Command-M and move the alias to Control Panels.

The launcher verifies the sibling's type and creator, finds its exact running copy or launches it and sends the Apple Event `ShP1/sUpd` to that process. The event only requests navigation. It cannot provide a path, choose software or trigger an install. SheepPkg declines the request during transfers, confirmation or schedule editing. A Finder identity check cannot establish publisher trust.

## Inside SheepPkg

- Discover (Command-D) opens All Apps, File Cabinet, Workbench, Sound and Print Shop. Left and Right change collections. Type to filter names, introductions, summaries and notes in the current collection. Backspace edits the query and Escape clears it. Use Up and Down or click a row. Click a preview to enlarge it, then click again to return.
- The receipt label describes the local record. Return or Release Notes starts full package and fork verification. Review Install selects just the chosen offer for review. Install is a separate action. Updates and Installed show four rows per page. Command-A selects all offers across pages.
- Updates (Command-T) checks the managed catalog. Software Update (Command-P) opens the scheduling panel.
- My Applications (Command-M) opens Installed after verification. Use Command-U to toggle the managed lists.
- Sources (Command-S) shows the local catalog and lets you choose another folder for manual work. Only the [host tool](update-feed.md) retrieves a remote feed.
- Advanced (Command-K) lets you verify, install and roll back local packages. Escape returns to Discover when idle. A custom manual destination stays separate from the managed Installed folder.

## Read the progress list

Checking walks the entire local catalog, including the two practice packages. Installing walks only the checked applications in list order across all pages. The bar measures the current package. The count advances after a complete check or successful installation. The bold row follows the work.

Cancel or Escape stops the current operation. Cancelling a check installs nothing. Cancelling an installation leaves completed installations in place. The lower box names the package where work stopped. Use Previous and Next or the Up and Down keys to inspect the batch. The lower box stays on the stopping point even when looking at another page. Scheduled checks wait while the stop or failure is displayed. Follow any staging warning before retrying.

Check Again verifies the catalog and rebuilds the offers from installed receipts. Review the checkboxes again. When an install leaves no offers, the final batch stays visible. Choose Installed to see every installed application, including earlier batches.

## Try it on a disposable Mac

Before replacing any app, copy documents, generated scripts and downloads out of its installation folder. A rollback or upgrade can move those files into a Previous or Retained folder even when all receipt checks pass. See the [family review](family-review.md).

Run `make doctor`, then `make update-disc CLASSIC_SDK=/path/to/ClassicSDK` with the pinned Retro68 image available locally. This optional target builds the updater and SheepPkg and checks all 16 releases for 14 applications against the original MacBinary forks and the pins in the PowerPC binary. The normal suite remains unchanged.

Use the Assets checkout at `1ee404dc2e7605b577ff75ea2803615adbd401f8` with the Git LFS illustrations
materialized. The default location is `../Assets/previews`. Set
`SHEEP_PREVIEWS` for another path. The host checks the packed app illustrations
against `updates/previews.json` before copying them to the disc. To regenerate
them, run `python3 tools/previews.py` from the Assets checkout and update the
pins from its `previews/resources.json` manifest after review.

SheepPkg embeds the five Discover tabs from an 82 by 185 RGB strip whose digest
is pinned in `updates/illustrations.py`. Keep the local support files in Installed
(Cues for CueSheet, Vault for TimeCapsule and SDK License for PressView).
SheepPkg itself comes with the disc. Use the extended suite at 1024 by 768 for
larger application windows.

1. Attach `build/update-trial/Sheep Updates.dsk` as read-only media. Copy the entire Sheep Updates folder to a writable test disk. Keep Packages beside Sheep Update.
2. Open Sheep Update and click the sheep or Update Now. New apps start unchecked. A newer release of an installed app is checked. Select a row and click the sheep or Release Notes (Command-L). Arrows change rows and Space toggles a checkbox.
3. Choose Install (Command-I). Open Installed (Command-U) to see active versions. In Finder each application and its SheepPkg Receipt live together under Installed in the copied folder. Close applications before replacing them.
4. For an upgrade trial, use a separate guest with `Upgrade.dsk` instead. It starts with SheepMonitor 1. Install version 7, check again, then choose Installed, Roll Back and Confirm. Escape cancels the prompt. After restoring version 1, Updates offers version 7 again.

Command-R rechecks the local catalog. Escape during a transfer requests cancellation. Completed packages stay installed. Each package has its own staging folder. Final readback and rename are synchronous. If rename recovery fails, inspect the staging and retained folders before retrying. Backups and displaced releases consume space until manually removed.

## Control panel and schedule

Command-P returns to the panel. Enable automatic checks to scan the adjacent Packages folder every week or choose a day or minute interval under Set Schedule. The minute interval is useful for testing. A check restarts the interval. Keep SheepPkg open in Discover or on the Software Update panel for scheduled checks. An overdue check can run when you return to either view. The Sheep Update launcher exits after opening the panel. Quitting SheepPkg leaves no background process. Checks do not install anything. Turn on the extra confirmation to review the selection after clicking Install. Escape cancels the prompt.

The app stores settings and the schedule timestamp in Sheep Update Prefs beside the application. Keep the whole folder writable. Automatic checks and extra confirmation start off. The download checkbox is disabled because only the [host refresh tool](update-feed.md) retrieves files. The guest sees a local catalog until you supply a new one.

A clean disc contains support files in Installed and no active receipts. Returning to Updates after a manual install rechecks the receipts and both forks.

## Scope and trust

The updater expects a complete local set of 16 packages. These are development releases. Numbers identify package revisions. The Size column shows package bytes rounded up to KiB. The build generates notes and pins from the same local catalog. Installed copies must match a known receipt and both forks. A missing package or unknown installation blocks the catalog. Restore the matching folder or use SheepPkg for diagnosis. Test missing media by temporarily renaming Monitor 2.shp in the disposable copy.

Trust starts with the updater binary. SHA-256 pins detect substitutions but do not authenticate the publisher. The updater leaves Apple's preferences, control panel and system software alone. Existing suite folders elsewhere are outside this catalog. A future installer should register one managed destination and preserve prior release pins across builds. Never infer ownership from a Finder name alone.

## Recovery update

If you installed the full catalog from `4101d2e`, quit the apps and
replace SheepPkg and Packages together on a disposable copy. Keep Installed.
Expect nine upgrades. Update SheepDisk with Scout, WaveDeck with CueSheet
and SheepEdit with ScriptDeck so both ends check the handoff. The other
three upgrades are SheepCommander, SheepArchive and TimeCapsule.
Check again after installation. Expect no remaining offers.

## Everyday app update

On a disposable copy with all current releases from `4ba91f9`, quit the
apps and replace SheepPkg and Packages together. Leave Installed in place.
Check for ten upgrades. SheepDisk, SheepEdit, SheepCommander, SheepArchive,
SheepFetch, Scout, ScriptDeck, WaveDeck, CueSheet and TimeCapsule each
have an upgrade. WaveDeck advances from 4 to 6. In the move from `5ce0606` to `4101d2e`, only WaveDeck changed. Install both ends of a handoff before trying it.
A second check should show no offers. Roll back Scout, check for its
single offer and reinstall it before [trying the search](search.md).

## Desktop window update

The 14 packages in that update advance one version from the catalog built at `500fba9`. The two SheepMonitor practice packages remain unchanged. The earlier hashes identify local installations only. Keep the matching Installed folder for the upgrade trial below. Check all 14 offers on a disposable copy before approving delivery. A clean catalog build does not exercise replacement or rollback in the guest.

## Native family update

For the current upgrade count, see [Recovery update](#recovery-update). The older releases below explain which receipts the manager can recognize.

SheepShell, SheepDisk, WaveDeck, SheepCommander, SheepEdit, Scout, SheepArchive, SheepFetch, ScriptDeck, CueSheet, TimeCapsule, PressCheck and PressView received [second releases](family.md). The manager recognizes exactly the thirteen corresponding version 1 package digests from the earlier illustrated catalog after checking the receipt, Finder identity and both installed forks. These old digests never authorize downloads. The [recovery tools](family.md#phase-c-recovery-tools) update four applications. SheepMonitor 3, ScriptDeck 2, SheepFetch 2 and 3, SheepArchive 2, SheepCommander 2 and CueSheet 2 are also recognized by exact receipt digest for rollback. SheepMonitor versions 1 and 2 remain in the catalog for the Vault exercises and receipt checks. Discover skips both practice entries. Arbitrary earlier development builds remain outside this path.

To repeat on a disposable clone of the prior illustrated installation, quit SheepPkg and the applications being updated and back up the entire Sheep Updates folder. In Finder copy SheepPkg, Sheep Update, Packages and Previews from the new disc over those four items together. Keep the existing Installed folder, its support files and any preferences. Launch the writable SheepPkg and choose Updates. Expect fourteen checked rows across four pages from the full illustrated release with SheepMonitor 2. A new copy in a different folder has separate receipts.

For the earlier upgrade from `707f468` to `500fba9`, a complete installation
had thirteen upgrades. PressView stayed at version 2. The current catalog
includes PressView 3. The shared SheepKit build changes application
forks even for utilities without new commands. Check each release against
the [catalog](../updates/catalog.py). Historical digests authorize local
inspection and rollback only.

Keep both numbered Vault packages with the installed journal. TimeCapsule
accepts the corresponding practice pairs from `a21642a`, `707f468` and
the current build. Verify both versions, install 1, stage 2, then recover.
Check that the journal retains both entries.

After guest shutdown, run the [offline checker](../tests/qemu_acceptance.py) with the emulator's SheepShaver tools on PYTHONPATH. Keep both catalogs beside their original packages. This checks every active install and verifies the previous forks and receipts for each changed title.

```sh
python3 tests/qemu_acceptance.py system.dsk new/updates/catalog.json --upgrade-from old/updates/catalog.json
```

### Earlier guest trials

On a disposable 640 by 480 Onyx guest with Mac OS 9.2.2, replacing SheepPkg and Packages (the launcher forks and previews were unchanged) offered two upgrades in the ScriptDeck 3 trial. After installing both, rolling ScriptDeck back to 2 left a single offer to reinstall 3. Command-N preserved an existing sample. Command-O reopened it from Documents:ScriptDeck with zero runs. Command-R returned 573 bytes. A stopped-disk comparison found all eight scripts unchanged and verified both forks and receipts for all fourteen active apps and both newly displaced versions. Each rollback can add another Retained folder.

The Onyx trial on 16 December 2026 installed all three upgrades, rolled SheepDisk back, saw a single offer, installed it again and checked for updates. Independent reads after Finder shutdown matched both forks and exact receipts for the 14 active copies, three previous versions and one displaced SheepDisk 2. Power loss during manual replacement of the manager and its media remains untested.

A second Onyx trial started from a clone of that stopped installation. Only SheepEdit, SheepCommander and Scout appeared. After all three upgrades the list was current. Scout selected the receipt in Finder. The stopped disk matched 14 active copies, six previous releases and one retained copy, including all 42 forks and 21 receipts. The direct six-upgrade path from the earlier illustrated release is unmeasured.

A third Onyx trial upgraded a clone of the second installation. The only offers were SheepMonitor 3, SheepArchive 2 and SheepFetch 2. A second check was empty. Finder launched the installed dashboard. Offline inspection after shutdown matched all 48 forks and 24 receipts across 14 current apps, nine previous releases and one retained SheepDisk copy. The final Platinum utility trial verified a two-fork archive round trip, duplicate refusal, rejection of a damaged local Depot package, recovery and process export. The guest network was disabled. The host used a private loopback HTTPS feed.

A fourth Onyx trial upgraded a clone of the utility installation. Only the [rehearsal and recovery apps](family.md#rehearsal-and-recovery) appeared. After installing all three, the next check was empty. The installed CueSheet drew the live Bell waveform on the compact desktop. Offline inspection matched 54 forks and 27 receipts across 14 current apps, twelve previous releases and one retained SheepDisk copy. Both Vault packages and all three generated WAV clips matched. Audio used a dummy output device.

A fifth Onyx trial upgraded a clone of the rehearsal installation. Only the two [print handoff tools](family.md#print-handoff) appeared. The next check was empty. After shutdown the 14 active copies, 14 previous releases and one retained SheepDisk copy matched all 58 forks and 29 receipts. The SDK license, two practice packages and three WAV files survived. Always set CLASSIC_SDK when changing PressView. The catalog guard rejects the known version 1 binary, but cannot distinguish every stale intermediate build.

## Illustrated catalog trial

The illustrated revision passed fresh 640 by 480 trials on Platinum and Onyx on 16 December 2026. A search for "cleanup" found SheepDisk from its introduction. Moving the Previews folder out of the disposable Platinum copy and reopening left the five embedded illustrations visible with an unavailable message for the screenshot. Onyx opened the enlarged WaveDeck preview and selected just WaveDeck for review. Both guests then completed a 14-app install with exact receipts and forks checked offline. The Kaleidoscope reminder covered several bottom navigation buttons on Onyx. Use the File menu for those commands.

The matching HTTPS catalog hash stayed the same across this artwork revision. The disc itself changed because it contains SheepPkg. Keep revisions in separate output directories and verify the whole disc independently.

## Expanded catalog trial

On 16 December 2026 two disposable SheepStation guests running Mac OS 9.2.2 with ROM v02.28 installed all 14 offers. Platinum at 640 by 480 covered a Sound search, preview enlargement, no results, recovery, release notes, selection on page three, all four pages and receipts. Onyx at 1024 by 768 used a disc generated by the private loopback HTTPS test. Escape cancelled after five installs. Check Again and Select All installed the remaining nine. Independent disk reads after Finder shutdown matched both forks and exact receipts for every app on each disk.

CueSheet showed live waveform progress on both guests using dummy audio. Version 1 clipped at 640 by 480. Version 2 fits that desktop. TimeCapsule found both practice packages on Platinum. The Onyx reminder covered part of the list. Native buttons follow the theme while preview content retains Platinum. Physical PowerPC hardware, audible output, migration from earlier development receipts and operating every installed application remain outside this trial.

## Earlier three-app Discover and setup regression trial

On 16 December 2026, two isolated Mac OS 9.2.2 guests installed SheepMonitor, SheepDisk and SheepEdit. Platinum exercised category filtering, keyboard navigation, notes, alias creation, refusal to replace an existing item and a cold launch from the Control Panels submenu. Onyx rejected setup from optical media and accepted it after copying the folder to the startup disk. At 640 by 480 the Kaleidoscope shareware reminder can cover lower controls.

After Finder shutdown, independent checks matched all three receipts, both forks per app, and the original Apple updater's two forks on both images. Six icon resources matched a Finder-created alias. The Platinum copy also had a combined icns resource. Its presence is optional. The catalog layout is tailored to the three managed applications and hardware remains unmeasured.

## Unified trial on 16 December 2026

On a disposable Platinum 9.2.2 guest, a Finder alias in Control Panels opened Software Update inside SheepPkg. Opening the shortcut while Discover was running changed the view. Finder's application menu showed one SheepPkg and no resident launcher. Installing SheepMonitor 2 exposed its version 1 backup in Advanced. After rollback, both the restored and retained releases matched their original receipts and both forks. The stock Software Update file remained beside the alias.

On a separate Onyx guest, Discover installed all three apps from the loopback HTTPS trial disc. Temporarily renaming SheepPkg produced a launcher error even with another copy elsewhere. Restoring the name recovered the panel. The shareware reminder overlapped lower buttons at 640 by 480. Both final guests powered down through Finder. An earlier disposable run hit a Finder type 10 error during shutdown after a forced quit of Network Browser. The cause was unresolved. That trial used manual alias placement. Physical hardware remains untested.

## Earlier two-application checks on 16 December 2026

The integrated disc came from a loopback HTTPS trial with a trusted local SheepPkg. The wrapper's disc validation test accepted that same file. The guest trials used read-only optical attachment through the emulator test launcher. Launch through the full graphical first-run wizard remains unmeasured.

On Platinum the minute schedule survived quitting and reopening. The list opened automatically after the interval with no new apps selected. Command-K launched the sibling SheepPkg and reactivated the existing window with its verified digest still visible. The updater respected confirmation cancellation and then installed all three apps on confirmation. SheepPkg saw the shared receipt. Under Onyx a check overdue while closed ran on launch and did not repeat on immediate relaunch. Both stopped images matched the exact application forks and receipts for all three apps.

Two isolated SheepStation guests ran Mac OS 9.2.2 with ROM v02.28. Platinum exercised upgrade, release notes, rollback cancellation, confirmed rollback, a missing package and recovery. Onyx exercised a fresh three-app install, launching SheepMonitor 2 and a fresh check. After both guests shut down, independent disk reads matched the two forks and exact receipts of all five copies, including the retained version. The Kaleidoscope reminder overlapped the bottom controls at 640 by 480. Transfer cancellation was too fast to observe. Physical hardware and power-loss recovery remain unmeasured.

### Single-update regression check

In the Platinum upgrade fixture, select all offers, uncheck SheepMonitor and install the other applications. Choose Check Again. SheepMonitor 7 should be the only row, with its checkbox visible and checked. Clear it and click the row name. The highlight and description should remain, with zero selected and Install disabled. Command-I should do nothing. Open Release Notes and return with Escape. The box should still be clear. Press Space to select the upgrade, then install it.

Passed on 16 December 2026 in an isolated 9.2.2 guest. After Finder shutdown, independent reads matched both forks and the receipt of each installed app and the SheepMonitor 1 backup.

## Checking list navigation

In Software Update, check SheepMonitor with Space and move down through the
14 offers. The last page should show PressView and TimeCapsule with Next
disabled. The count should still read “1 selected”. Click Previous and Next,
then return to the first page and confirm only SheepMonitor is checked.
Run this at 640 by 480 in Platinum and Onyx. No installation is needed.

[SheepKit list geometry](../kit/SheepKit/ListPage.h) supplies the row and
button bounds for drawing and hit testing. [Catalog layouts](../kit/SheepKit/PackagePages.h)
keep four rows in Software Update and five in Discover and Advanced.
A click in an unused row on a partial page must leave focus unchanged.
The manual package tests exercise the boundaries without a running guest.
