# Regression and migration guide

## Host checks

Use a clean local commit, the [build prerequisites](../README.md) and a cached pinned compiler. Run `make regression` from Apps. It creates two temporary local clones under build, checks out the same commit, runs the fixture and stream tests, packages CueSheet, the default 14 applications and their native installer, and checks all packaged application and document icons. It mutates disposable copies of the disc, application and manifest. Each change must fail for the expected reason. The final comparison checks both forks, Finder metadata, versions of the build tools recorded in the manifests and the generated clips. The temporary builds are discarded. Existing out directories stay untouched.

The compiler probe prints an expected invalid initializer diagnostic for the unmodified PowerPC declaration. It also requires successful compilation with SheepKit on PPC and the stock scalar declaration on 68K. Investigate any change before updating the toolchain. This probe cannot establish runtime compatibility.

For PressView use two independent clean checkouts of the same commit. In each, run `CLASSIC_SDK=/path/to/classic-sdk make extended`. In the first checkout run the following command using its trusted manifest digest.

```sh
python3 tests/suite.py out/extended --negative --pin "${digest:?Set the trusted manifest digest}" --compare "$second/out/extended"
```

Record hashes for each delivered image. Comparing payloads allows the envelopes to differ. Check the [artwork procedure](artwork.md) separately when changing a master. A successful host run leaves guest behavior unmeasured.

## Application migration

1. List authored sources, original resources, creator and file types, dependencies, licenses, fixture inputs and working limitations. Remove lab paths, host-share requirements and private SDK material. Keep optional projects separate.
2. Select the SheepKit event loop, use the narrow PPC overrides and add the target to the appropriate build file. Keep app-specific logic local until the next consumer demonstrates the need for sharing.
3. Declare the application and any companions in [suite packaging](../tools/suite.py). Check layout, case, both forks, distinct creator codes, Finder flags and generated resources. Exclude alternate test builds and helper tools. Document the first useful task in [family.md](family.md).
4. Run the host checks above. Use an owned guest and disposable writable fixtures for the following checks. Preserve the prior candidate. Keep private captures, IDE files and disks outside Git.
5. Record results for that revision. Carry a failed attempt and its retry separately. Report partial coverage explicitly and link follow-ups before closing a tracker.

## Guest checks

For each appearance use a separate writable Mac OS 9.2.2 clone. Record guest version, ROM, memory, theme, source commit, manifest digest, image SHA-256, network and host-share settings. Give the target a distinct name. In Finder copy the complete Applications folder into an empty location, eject the disc, confirm the absence of a Unix volume and launch from the copy. Never replace a system Applications folder. Use the same image on Platinum and Onyx.

| Workflow | Required observation |
| --- | --- |
| CueSheet | Follow [the document and audio procedure](guest-test.md) using Applications/Player and Applications/Cues for suite media. Test Finder open and drop, Hold after relaunch, recent scores, missing sound recovery and [long playback](stream.md). Keep test media separate. |
| SheepShell, SheepDisk, ScriptDeck | Compare the direct-child report to known inputs. Check logical fork sizes and Finder reveal. Cancel a long scan and retry. Use [the investigation procedure](investigations.md) to check handoff, baseline changes and scripted selection. |
| SheepMonitor and Scout | Refresh and pause a live process list. Search for a known name, verify the result set and reveal the intended file. |
| SheepEdit and WaveDeck | Confirm search selection and line jump in a known file, then reopen the saved copy. Play a known WAV and a generated tone and record exact output where possible. |
| PressCheck and optional PressView | Export more than 32 entries. Change just the resource fork without changing length. Rescan and verify the row and digest. Browse the exported result on page two and check full paths for duplicate names. |
| SheepCommander and SheepArchive | Compare original, copy and restored file by both forks, type, creator and flags. Repeat with a collision and corrupted package. Verify existing files remain intact. |
| SheepPkg and TimeCapsule | Use separate empty targets. Install, upgrade and roll back. Verify the receipt and both forks. Quit after staging, relaunch and recover. Distinguish staged recovery from interruption during a write. |
| SheepFetch | Offline, reject an invalid list. In a separate controlled session use a trusted endpoint and independent length and SHA-256. Test a mismatch, then a good download. Record actual network settings. |

Check keyboard navigation, disabled controls, long names, narrow layouts and custom content under each appearance. Quit normally, confirm guest shutdown and review error transitions. Recheck the input image digest.

## Per-run record

Copy this table to the private evidence directory. Use one row per attempt.

| Build and image | Guest and theme | Task and fixture | Expected | Observed and evidence path | Outcome and follow-up |
| --- | --- | --- | --- | --- | --- |
| | | | | | |

## Review corrections

An omitted pin is a local consistency check. An explicitly empty pin now fails. The suite verifier checks the actual directory, rejects extra entries and symlinks, and reconstructs SHA256SUMS from the manifest. Move unrelated files out of the suite directory before rebuilding. The two-build check now compares both Monitor package inputs and the first 32 KiB of both partitioned discs. These checks cover known inputs and repeatability. They cannot authenticate a publisher or prove that a Mac can read a disc. Separate build and verify commands prevent parallel Make from starting verification early.

## Phase C managed inbox

For the historical SheepFetch 3 test, build the updater from `c921007`. The [four upgrades](#phase-c-recovery-results) were observed in that trial. For a new run, compare the installed receipts with the versions in the [catalog being tested](../updates/catalog.py).

Use a disposable guest with all fourteen releases from `6edb693` and eight
ScriptDeck examples in Documents. Follow the [update guide](updates.md#native-family-update).
Use a controlled Sheep Depot containing Monitor 1 and 2, plus a third
entry with one changed byte and the original checksum.

1. Before downloading, open Command-H in SheepPkg and refresh. Require zero
   rows and disabled Install, even with a populated adjacent Packages folder.
2. Upgrade only SheepFetch. Open the Depot in the installed copy. Cancel
   Save in, then try an empty read-only folder. Reload must preserve the
   selection. Relaunch to restore the default.
3. Download both good packages. Repeat one download and verify the original.
   Reject the altered entry. Check for stray temporary files after shutdown.
4. Command-H in SheepPkg must show only these two releases. Check Manual Apps
   as the target. Verify and install 1, upgrade to 2 and roll back. The
   managed Monitor must remain at 4. Shut down and record both forks of
   every workspace file and managed app together with the receipts.
5. On a clone, roll managed SheepFetch back to 2 and reinstall 3. Reopen
   the two downloads in SheepPkg and verify them in SheepFetch. Compare
   both workspaces, the previous Fetch installation and all managed receipts
   against the first audit and the two trusted catalogs.

## Phase C recovery results

The private Platinum 1024 by 768 trial used the exact application forks
from the four new packages. Two 84,842-byte data forks were identical.
The 2,929-byte resource forks differed by one byte. SheepCommander showed
Res diff for this pair and Data diff for abc versus xyz. A copied editor
matched both forks. Refresh cleared the verification marks.

SheepArchive preserved a verified selection after cancel, refused optical
media and restored the expected 76,149 data bytes and 2,936 resource bytes
into a writable folder. Repeating Restore preserved the existing file.
SheepFetch detected a destination renamed in Finder. CueSheet left two
different Bell.wav sources unresolved, then repaired a different three-cue
show from two folders. The saved copy reopened. All three paths, notes and
the cue order matched the stopped disk. Sound Manager used dummy output.

The 640 by 480 Onyx upgrade from the SheepFetch 3 trial offered exactly
SheepCommander 3, SheepArchive 3, SheepFetch 4 and CueSheet 3. Recheck
offered none. The stopped-disk comparison verified the active 14 apps,
four previous releases, their receipts and both forks of 14 workspace
files against the earlier disk or trusted package bytes. SheepFetch
verified a file on an optical volume, refused a write, reported the
missing volume after Finder ejected it and verified a local file after
reselection. Ejection happened between transfers. Neither mid-transfer
removal nor physical Macs were measured. Both guests ran Mac OS 9.2.2
with v02.28, guest-controlled memory, networking and host sharing off.

## Portable suite CI

The Portable suite workflow runs on clean Ubuntu runners for pull requests and
pushes to main. It checks the Retro68 digest format, pulls that image, then
runs the compiler without networking. Docker writes as the runner so the
temporary checkouts can be removed. To reproduce the ownership check on Linux
with the image cached, run `make regression DOCKER_USER="--user $(id -u):$(id -g) -e HOME=/tmp"`.
The workflow uploads no images. It covers the portable suite and installer.
Extended builds, private previews and guest tests remain separate.

## Release rehearsal

1. Use a fresh clone of the reviewed revision. Run `make doctor`, `make regression`
   and `make suite setup` without Assets. Check the two `SHA256SUMS` files in
   their own directories. Each contains a file named `Suite.dsk`. Keep the
   suite and installer in separate directories throughout delivery.
2. Record the full source revision, compiler digest and manifest digest for
   each image. Require a clean build. Keep each manifest with its matching
   image and checksums. Compare both forks, file types, creators, Finder flags
   and generated WAV hashes across builds. HFS dates can change the image
   digest even when installed payloads match. Pin the exact image tested.
3. Use the complete CueSheet image for the sample show. A lone MacBinary
   application omits its companion audio. For managed delivery follow the
   [separate build](start-here.md#2-choose-one-delivery-path) and record the
   SDK and Assets revisions. Verify the [catalog](update-feed.md) independently
   of the wrapper's whole-disc checksum. Keep previews, licensed installers
   and guest evidence private pending rights review.
4. On a disposable writable copy, check four offers and temporarily rename
   the second package in Finder after checking. Require a missing-file error
   and one completed install. Shut down, reboot, restore the name and check
   again. Verify the first application and receipt survived. Start the rest,
   press Escape during transfer, then choose Check Again. Completed items
   should stay installed. If cleanup failed, inspect the staging and retained
   folders before retrying. Never replace the whole Installed folder.
5. Finish the batch. Verify no remaining offers, exact receipts and both forks
   against the catalog and packages. Record the guest version, appearance,
   disc digest and results. Cooperative cancellation does not test a power cut
   during replacement. Keep those claims separate in the release notes.
6. Require owner approval of the release revision, contents, checksums and
   distribution rights before tagging or uploading. Retain the prior trusted
   image and pin together for recovery.

### SheepEdit focus and menu state

Try both the Find field and the document. With no selection, Cut, Copy and
Clear should be dimmed. Select text and check all three again. Copy a word,
select a different one and Clear it. Undo should restore the document
selection. Paste should insert the copied word. With Find focused the
document Undo button and menu command should both be disabled. Escape
should return focus to the document. Check the focus ring after switching
applications and back, including at 640 by 480 in Onyx.

### SheepEdit changes and document identity

At 640 by 480 in Platinum and Onyx, open a known file. Compare the title
bar and the source name. Edit a line, then try New, Open, the close box,
Command-W and Quit. Escape must retain the edits and Undo. Try Save,
then cancel the destination dialog or try an existing name. Verify the
original file and the edited buffer separately. Save to a fresh name and
reopen it. Check the title, contents and clean state. Choose Don't Save
before Open and cancel the chooser. The next Close must still ask.
Send Quit twice by Apple event to a modified document in SheepEdit and
CueSheet. Neither attempt should prompt, arm a discard or quit.

### SheepEdit Finder drops

Repeat in Platinum and a Kaleidoscope scheme such as Onyx, including the
compact window. Start with Finder in front and a clean source document.

1. Drag one saved SheepEdit copy across the toolbar, Find field, gutter,
   source and scrollbar. Only the source should outline. Leave, reenter
   and cancel. Check for stray outlines, changed selection or stolen focus.
2. Drop on the source with Find focused. Activate SheepEdit and type.
   Verify the new title, text, caret, line count and scroll position against
   Command-O. Undo must never bring back the previous document.
3. Edit, cancel Discard Changes, then drop. Verify the edits, selection
   and Undo survive and the next Discard still requires confirmation.
   Try again behind both Open and Save dialogs, then cancel each dialog.
4. Try multiple files, a folder, alias, application, untyped file and a
   24 KiB + 1 byte file. Expect no outline or replacement. Try a TEXT file
   containing NUL and one with 900 returns. Expect a read error on release
   and unchanged contents. Retry with a valid file, quit and relaunch.
5. Where DragLib is unavailable, confirm launch, Command-O, Finder Open
   Documents, Find Previous and Save a Copy still work.

### Focus and command ownership

Repeat at 640 by 480 in Platinum and Onyx with a private writable copy
and a read-only disc. Record the focused control and the result separately.

- In CueSheet play the first clip and edit the second armed cue. Quit
  during playback. Confirm the note remains and Stop works. After Stop,
  cancel Save from the close question. Close must ask again. Save to a
  fresh name, relaunch and compare the title and note. Try Open Recent
  over modified work and cancel before allowing a replacement.
- In Scout press Command-3 and type a known fragment. Select, copy, cut,
  then paste. Compare result counts. Switch channels and try Escape.
  Change applications and check the ring leaves the inactive field.
- In SheepShell select a transcript row. Inspect Edit and try Command-X.
  Paste the Scout fragment. Verify the transcript survives, the field has
  focus, no command ran and the status no longer reports a selected row.
- In Commander use Tab and both horizontal arrows. Compare the direction
  and destination to the folders you chose. Check empty panes, folders,
  identical locations and collisions. Copy a two-fork file, then verify
  it. Repeat against a locked volume and check the error and destination.

For a focus regression, copy more than 44 characters and focus SheepEdit
Find. Paste should be dimmed until the Clipboard fits. Switch to Finder
and back. The focus ring must follow activation. In Commander choose
the same folder on both sides. Check that the hint agrees with the
disabled Verify command, including while a transfer is busy.

## QuickDraw edges

Run this after changing offscreen drawing or clipping. [EdgeTest](../tests/EdgeTest.c)
is a private PowerPC probe outside the shipping suite. From the Apps root
with the [build prerequisites](../README.md#build-and-test), use a fresh output directory.

```sh
mkdir -p build/edges
docker run --rm --pull=never --platform linux/amd64 --network=none \
  -v "$PWD:/src:ro" -v "$PWD/build/edges:/src/build" -w /src \
  "$(cat tools/retro68.lock)" sh -ec '
    cmake -S . -B build -DRUNTIME_PROBES=ON -DCMAKE_BUILD_TYPE=Release \
      -DCMAKE_TOOLCHAIN_FILE=/Retro68-build/toolchain/powerpc-apple-macos/cmake/retroppc.toolchain.cmake
    cmake --build build --target EdgeTest_APPL'
python3 -B tools/warm.py build/edges/EdgeTest.bin
```

Check for creator `EdT1` and both fork digests. Transfer the intact MacBinary
to an owned disposable Mac OS 9.2.2 guest and decode it there, or use a
fork-preserving read-only test disc. Keep captures local.

1. Open at 640 × 480. Confirm **Buffered**. **Direct (fallback)** means the
   buffer was unavailable and the buffered check remains unmeasured.
2. Start at the upper left. Press **Command-N** three times to visit the
   other corners clockwise. At each stop wait for the white square to arrive.
   Check that all 16 × 16 pixels are visible, the previous mark has cleared
   and the four coloured strips reach the field edges. Save each state.
3. Choose **Draw Directly** (Command-D). Confirm **Direct** and repeat all
   four corners. Compare matching 320 × 176 field crops at content offset
   (24, 48) within the same theme and depth. Expect identical pixels with
   the pointer outside. This exercises the fallback renderer without forcing
   allocation failure.
4. Cover and expose the field. Check the same corner again, switch back to
   buffered drawing and quit. Record the OS, theme, depth and any differences.
   See the [coordinate example](classic-practice.md#check-all-four-edges-of-an-inset-drawing).
