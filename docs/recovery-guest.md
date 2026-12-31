# Check that a failed operation leaves your files intact

Run both exercises on one disposable clone. You will create a name
collision in SheepCommander and an incomplete installation in TimeCapsule.
After shutdown, compare the affected files and receipts with the trusted
build. Keep real files and existing installations out of this trial.

Use a [verified suite](../README.md#verify-and-develop) and keep its
matching `build/Vault` directory. Follow the [guest setup](regression.md#guest-checks)
on separate Platinum and Onyx clones with networking and host sharing off.
Use 640 × 480 and default preferences. Copy Applications to the desktop
in Finder and eject the disc. Use the same writable copy for all steps
on that clone.

## Resume a complete Draft

1. Open TimeCapsule beside its fresh Vault. Press 1 then I. Check that
   version 1 is current in entry 001.
2. Press 2 then D for **Pause at Draft**. Wait for “Interrupted at Draft.”
   Entry 001 should still be current. Quit and reopen the same app.
3. Check that the recovery source is version 2. Press R once. Confirm
   entry 002 is current with version 2 and entry 001 remains listed.
   Quit TimeCapsule.

This stops after the application and receipt have been written. For the
later Ready stage, follow [Recover an update](utility-guest.md#recover-an-update-in-timecapsule).

## Try a name that differs only in case

1. In SheepCommander, hide Comparison with Command-J. Open **Player**
   in the left pane and **Cues** in the right. Select CueSheet on
   the left and check the direction reads Left to right.
2. Switch to Finder. In the copied Cues folder rename `Bell.wav` to
   `cuesheet` in lowercase. Leave the file contents alone.
3. Return to SheepCommander and press Command-U. Check that CueSheet
   shows **In use**. The file system treats the two spellings as one name.
4. Check that Copy is disabled. Press Command-K. Check the lowercase file still has 1,411,244 data bytes
   and zero resource bytes. Stop if the copy succeeds.
5. In Finder rename the lowercase file back to `Bell.wav`. Return to
   SheepCommander, press Command-U then Command-K. Expect **Verified**
   beside both copies of CueSheet. Quit SheepCommander.

If the staged release changes between preview and recovery, TimeCapsule
stops and refreshes the preview. Check the version and next entry number
before pressing R again. If you did not expect the change, quit and keep
the whole Vault for inspection.

## Reject an incomplete Draft

Use only the empty folder you create below. If Vault already has a Draft,
preserve the entire Vault and start again on a fresh clone.

1. In Finder open the copied Vault. Check for Entry 001 and Entry 002.
   Create an empty folder called `Draft` beside them. This simulates the
   state after creating the folder but before writing either file.
2. Open TimeCapsule. Check that **Draft** and the error number
   appear with the full instruction to check SheepMonitor and SheepPkg
   Receipt. Install and Recover should be disabled. Press R then I. Check the warning
   remains and no installation starts. Quit.
3. Rename **only your empty test folder** to `Incomplete`. Reopen
   TimeCapsule. Check version 2 remains current in entry 002 with entry
   001 below it. Quit and shut down the guest normally.

## Compare seven files after shutdown

Use the [read-only HFS+ setup](archive-failure.md#compare-the-restored-forks).
Set `diagnostics` to the trusted diagnostics directory, `disk` to the
stopped private clone and `pin` to the suite manifest SHA-256. Keep
the guest disk unmounted. From the Apps root run the following command.

```sh
PYTHONPATH="${diagnostics:?Set the diagnostics directory}" python3 -B tests/recovery_forks.py \
  out/suite build/Vault "${disk:?Set the stopped clone path}" --pin "${pin:?Set the trusted manifest digest}"
```

Save the JSON with your [run record](regression.md#per-run-record).
The check compares Bell.wav and both copies of CueSheet with the disc.
It checks both practice applications and both receipts against the
matching packages, including both forks, type, creator and Finder flags.
It ignores the Finder initialization bit. The two versions have equal
lengths, so compare the digests. Check the warnings and journal order
by eye. In Finder confirm there is no Entry 003 or Draft in the test Vault.
This exercise cannot establish what happens during a power loss.
