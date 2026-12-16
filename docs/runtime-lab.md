# Runtime Lab · 15 December 2026

## What belongs in the workflow

Use an unmodified Mac OS 9.2.2 install as the required guest. Keep the same PowerPC application payload on a second disposable installation for differential checks. Test updates individually before combining them. A library being on disk, an import stub linking, a fragment initializing, and a real call succeeding are separate observations.

| Component | Installed here | Glasgow mirror | Decision |
|---|---|---|---|
| URL Access | 2.5 | 2.3 | Preserve the later runtime. Require local checksum verification to work without it. |
| Open Transport | 2.7.9 | 2.7.6 | Preserve the later networking stack. |
| AppleScript | 1.6 | 1.8.3 | Keep 1.6 as the floor for this image. Add 1.8.3 to the script test matrix as a second guest. |
| CarbonLib | 1.5 | 1.6 | Keep optional. Use the dedicated Carbon target with its own SIZE flags. |
| Software Update | 1.2 | 1.2 | UI study only. Separate scheduled discovery from consent to install. |
| Disk First Aid | 8.6.1 | 8.6.1 | Verify final read-only distribution media in the guest for each packaging change. |

Versions describe our specific 256 MiB v02.28 guest, offline with no shared filesystem. They are not minimum system requirements. No physical PowerPC measurement. Seven independent boots had normal system error initialization and guest powerdown. The initial runs used stock software. See the separate authorized install results below. The downloaded files are private lab inputs, hashed locally without publisher authentication.

## Reproduce the probes

Run `bash buildprobe` and `bash buildcarbon` in the Apps checkout (outputs under `build/probes` and `build/carbon` respectively) using the pinned Retro68 image. Use the same HFS staging process as for test media, installing MacBinary with both forks. Test only in disposable guests. None of these probes belongs on user media.

- RuntimeLab reads each named extension or control panel's vers 1 resource. The OSA engine returned version 1.6 and computed 42. Every URLAccessLib symbol used by SheepFetch resolved. No connection or modern HTTPS claim follows. Navigation Services was absent at the literal Extensions path tested. The running probe links NavigationLib, so that lookup is insufficient to detect capability.
- The classic dynamic CarbonLib connection returned -2821. The first dedicated Carbon build linked but failed during launch before main. The initial revision added a console pause and adjusts declarations. That revision was subsequently tested on both CarbonLib versions. No evidence yet isolates the cause to Retro68, the OS install, or SheepStation.
- CatalogProbe uses InterfaceLib in a classic application. FSpMakeFSRef and FSOpenIterator succeeded. FSGetCatalogInfoBulk in groups of 16 returned 164 Extensions entries ending with [errFSNoMoreItems](https://dev.os9.ca/techpubs/new/File_Manager/ResultCodes/ResultCodes.html). PBGetCatInfoSync also returned 164 entries ending with fnfErr. This confirms matching counts only. Before integration compare names and both logical fork sizes against a generated fixture, include a changing directory, check cancellation and time both paths. Preserve the final partial batch.
- Repeat ScriptDeck compile, save, reopen and SheepShell folder events using names containing spaces and accented characters, aliases and a deliberately missing target. Compare results and errors on 1.6 and 1.8.3. Keep the host bridge optional.

## Isolated installation results

Two independent private clones of the same installed system each received one recommended Apple update. Both completed an installer-requested restart followed by authentic guest shutdown. The observed system error word showed only the two expected initialization cycles. Both used the same optical test payload with SHA-256 `349a6b1a07d83978fe98855d061f207609651e6ac56f11c7e4e718d0d8689c13`. For the later combined installation see [Shelf](shelf.md).

| Guest | Observed after restart | Result |
|---|---|---|
| AppleScript only | AppleScript 1.8.3 and CarbonLib 1.5 | Version resource and live OSA engine agreed. Arithmetic returned 42. A compiled FolderReport reopened after quitting ScriptDeck and returned the expected totals. |
| CarbonLib only | AppleScript 1.6 and CarbonLib 1.6 | The identical dedicated CarbonProbe failed before main on both 1.5 and 1.6. Dynamic loading returned -2821 in both configurations. |

Both classic catalog comparisons counted 164 items by each method. Both SheepFetch URL Access symbol checks passed. ScriptDeck compiled FolderReport beside the writable app copies. Targeting the read-only Automation folder via SheepShell returned two entries, 193,548 data bytes, 1,555 resource bytes and zero unknown sizes. The two MacBinary headers independently give 77,173 + 116,375 and 432 + 1,123 bytes. Both guests reported user cancellation and reproduced the correct result on retry.

On the Carbon guest a delayed picker run reached 684 ticks and stop reason 2. ScriptDeck starts the cooperative 600-tick deadline before the folder picker completes. A quicker selection succeeded. Move the interactive prompt outside the timed section for this built-in workflow before drawing performance conclusions. These tests do not establish that one AppleScript version is faster.

Continue supporting stock AppleScript 1.6 and include 1.8.3 for compatibility checks. Keep CarbonLib as a diagnostic configuration. The [follow-up](runtime-comparison.md) isolated the startup problem to the probe’s SIZE resource. Keep the successful classic InterfaceLib path for the file tools.

## Distribution finding

On the original candidate 02 extended image, Disk First Aid reported incorrect reserved fields in multiple catalog records. A one-file HFS control reproduced it. In a separate copy, clearing the two duplicate file start words at offsets 24 and 34 of classic file records fixed the warning. The actual extents at offsets 74 and 86 remained untouched. Apple's [HFS checker](https://github.com/apple-oss-distributions/hfs/blob/main/lib_fsck_hfs/dfalib/CatalogCheck.c) checks dataStartBlock and rsrcStartBlock for zero.

The exact-image experiment visited 21 files, changed 72 bytes and passed Disk First Aid. SheepShell launched and reported both volumes. Preserve the current candidate for comparison. Add a validated construction step before final readback and manifest generation, then repeat fork, metadata and checksum checks. Never apply the lab script to user volumes. The trial is outside the release workflow and has no release manifest.

## Version evidence

- [Glasgow archive](https://machut.net/mirrors/www.gla.ac.uk/macos9/index.html) lists standalone updates across OS versions. It is not a latest-version catalog.
- [Apple URL Access Manager reference](https://leopard-adc.pepas.com/documentation/Carbon/Reference/URL_Access_Manager/URL_Access_Manager.pdf) describes the shared URL transfer service.
- [TidBITS on the 2002 AppleScript update](https://tidbits.com/2002/07/01/apples-busy-update-week/) distinguishes the classic and OS X downloads. [Apple's release notes](https://leopard-adc.pepas.com/releasenotes/ScriptingAutomation/RN-AppleScriptOlder/index.html) require OS X 10.2 for 1.9. The latest standalone classic version found was 1.8.3.
- [CarbonLib archive](https://www.macintoshrepository.org/17069-carbonlib) lists 1.6.1 from September 2003. Its presence does not establish a supported standalone updater for a natively booted 9.2.2 machine.
