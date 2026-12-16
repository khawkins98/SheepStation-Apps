# Native SheepStation disk service

See [running without SheepStation](compatibility.md) for portable behavior and test coverage.

## Using the apps

The PowerPC distribution works with no helper, network connection or shared folder. The optional native service requires the matching SheepStation core build. In SheepShell type `station` to see the primary ATA device's capacity, write mode and host export permission, followed by the Mac volume table. The image may contain more than one volume. The response gives no host path and makes no assertion about which partition contains a selected folder.

1. In SheepShell run `du` on a folder. Press Command-I to open the measured map in SheepDisk.
2. In SheepDisk press Command-I for Station Disk Info. Re-query after changing the grant. Messages in a window or transcript describe the last request.
3. Choose File > Send Rows to Host (Command-H) only when you want to disclose the current folder's child names, file or folder kinds and logical fork sizes to the host. The operation includes both forks regardless of the visible weighting. Folders carry recursive totals. No file contents, parent paths, snapshots or shell commands are sent.
4. The host writes a single SheepDisk.txt in its private inbox. Move a previous report aside to receive another. If confirmation fails, inspect the destination before retrying. Command-S still saves the ordinary report inside Mac OS.

Use a complete live map with at most 256 immediate children. For larger sets, drill into a folder or save locally. Offline snapshots, partial scans and the changes list cannot be sent. A missing or denied service leaves the map available.

## Mac Settings

With the matching local SheepStation wrapper and engine on `feat/guest-software-delivery`, start a trusted installed Mac OS 9.2.2 guest with separate disks and Shared Folders disconnected. Open **Mac Settings → Guest Services**.

Choose **Disk info** for capacity and write mode, or **Info and reports** to receive reports as well. Choose **Off** to withdraw access. Access is session-only and applies to the whole guest. The wrapper waits for an engine readiness message. A previous engine may never send one.

Choose **Save Report…** to select a host folder for a pending SheepDisk.txt. The guest cannot browse that folder. Existing files are preserved. Save before shutdown or recover pending files under `~/Library/Application Support/SheepStation/Guest Reports/Run-*/`. A failed save can be retried in another folder.

## Command-line setup

The first matching command-line build was the macOS emulator on local branch `feature/native-disk-service` (core commit `8afdd10011799d015205d14f1c0815a2b19469b5`). Its guide is docs/dev/STATION-DISK.md. Start a trusted disposable guest with ExtFS disabled and a private empty inbox on a local disk. Keep it outside shared or synced trees. Set NS_STATION_INBOX to the absolute path when launching the emulator. With the slot wrapper use `--setenv "NS_STATION_INBOX=$inbox"`. The previous Python publisher is unnecessary.

```sh
inbox=$(mktemp -d)
# Start the isolated emulator with that path. No access is granted yet.
(umask 077; printf 'info\n' > "$inbox/allow")
# Only when ready to accept reports from the entire guest
(umask 077; printf 'info+export\n' > "$inbox/allow")
# Withdraw the grant before the next request
mv "$inbox/allow" "$inbox/withdrawn"
```

The host rechecks access for every frame and publishes without overwriting existing files. The grant applies to the whole guest, including other software. Never depend on this channel to establish the accuracy or identity of guest data. The report is printable text with nonprintable bytes, backslashes and non-ASCII MacRoman escaped as hexadecimal. Operations run synchronously. An interrupted export may require a manual retry. A crash can leave a hidden .SheepDisk.partial staging file. Review it before another attempt. The host accepts up to 512 requests per second and permits ten seconds per transfer.

[The client](../kit/SheepKit/StationNative.h) verifies both low-memory signatures before each Mixed Mode call. It reuses the register-return stub from the core's Guest Tools settings application. The original, unmodified settings dispatcher returns zero on an unknown probe. When no native reply is recognized, only the information query attempts the [older read-only publisher](station.md). A native denial is final. Older hosts have no export path. Without both signatures the client skips both transports.

## Test record

Local evidence lives at `~/Developer/SheepLab/NativeDisk/index.html`. The binaries came from Apps `2cf8f513d81dc0899dc447e13e0a8e92f94ffb1e`. Subsequent Apps changes add tests and this guide. The default 14-app build passed the independent two-clone comparison. Both packages passed negative inventory checks.

| Local directory | Manifest SHA-256 |
| --- | --- |
| Apps/out/suite | `aa658a721d2da35fabb1adeff2b09c596a0e19b520fbd2e0b7580003350593e2` |
| Apps/out/extended | `5aef9d707dea0a353ca6566f16339f861ba7e98f694b8b4f1dab5a03aecfa7eb` |

Both disposable Mac OS 9.2.2 guests used ROM v02.28, 256 MiB RAM, 32-bit color, no ExtFS, networking or clipboard integration. After copying the default suite and ejecting the installer, both Platinum and Kaleidoscope Onyx reported 2,147,483,648 bytes, read-write. Both refused export under info-only access. The enabled report matched the 14 MacBinary headers, WAV data and two Vault fixtures. The 16 rows totaled 5,643,238 data bytes and 47,498 resource bytes. The two appearances produced byte-identical reports. A second send from Cues preserved the old file. A retry after moving it produced three WAV rows totaling 4,233,732 bytes. Revocation blocked the next send and Command-S still saved the local report.

A fresh unmodified core built at `641ce3cff04288a8df238e21a1ed3c6ad83559bc` ran the same installed Platinum apps. The volume table, 22-entry handoff and unavailable-export notice all worked. All three guests reached authenticated powerdown without a timeout. The native and unmodified emulator SHA-256 values were `e86235a1f663c847fa8159922b5a0101bbacde9a0a457389b1ad9341454c6f20` and `2edafd86586286645223b6580b4a295c7cea477bb9c945927fcb17694f598776`.

Run `make test` for client-side simulated missing and partial signatures, interruption at discovery, begin, row and commit, and fallback tests. Run `make -C SheepShaver station-disk-unit-test guest-settings-unit-test` in the matching engine for protocol, grant, expiry and no-overwrite checks. Mid-transfer withdrawal was tested in the host harness. Live guests exercised withdrawal between sends. No physical PowerPC, multi-drive association, hostile guest isolation or worst-case latency was measured.

### Repeat the package comparison

Use an untouched copy of Applications from the same default build. Send its rows, move the host report aside, descend into Cues and send again. Run [the report check](../tests/host_report.py) against the checkout that produced the disc, including its out and build directories.

```sh
python3 tests/host_report.py "$build_root" "$reports/Applications.txt"
python3 tests/host_report.py "$build_root" "$reports/Cues.txt" --cues
```

The check compares each row to binary header or fixture lengths in any sort order. It rejected a changed resource length, a duplicate name and truncation in disposable test copies. Preserve the trusted distribution manifest separately. The comparison cannot authenticate a report's sender.

## Wrapper and compact display follow-up

Local wrapper `9372491b` includes core `de944f49`. A standalone harness compiled the wrapper's Rust session code with a fixture entry point. It consumed the real engine readiness line, changed grants during a live guest session and saved the pending report. Platinum covered Off, info-only, export and revocation. An Onyx run also exercised the product launcher with streamed logs. These runs did not drive the graphical grant controls or the native picker.

The original fixed-size windows extended beyond a 640 × 480 Onyx desktop. Apps `28d06c8` opt into smaller LabKit document layouts when the normal window plus frame allowance would exceed the screen. SheepShell keeps 16 transcript lines in this layout. SheepDisk uses seven rows for paging through changes. The minimum target for these two layouts is 640 × 480. Other apps still use their own sizes.

The clean default build (`make suite`, manifest SHA-256 `bdc0aaa6ea991ea141d586123e26f46bc2cb6d9f7545429a17b621f1a596dfbe`) ran from the Apps disc on disposable Platinum 1024 × 768 and Kaleidoscope Onyx 640 × 480 guests. In each, run station, du, Command-I and then Command-H in SheepDisk. Both measured 22 entries and sent identical 16-row reports with 5,643,266 data bytes and 47,498 resource bytes. The package checker matched each named row. Switching Off prevented another send. Both sessions reached guest powerdown with ROM v02.28 and Mac OS 9.2.2. This check covers the map and report workflow. Changes-list paging and physical hardware remain unmeasured.

Local evidence is under `~/Developer/SheepLab/NativeDisk/Wrapper/` in Small and Wide. Recheck each report with `python3 tests/host_report.py . /path/to/Saved/SheepDisk.txt` from the corresponding Compact worktree.

### Packaged wrapper follow-up

With wrapper `0bf46bc3` the local WebKit acceptance build drove a fresh Platinum clone with the original installed D2 apps. It exercised the live access buttons, waited for Finder, launched SheepShell, ran du, opened SheepDisk with Command-I and sent the report with Command-H. After selecting Off, the Save Report button still offered the pending report. Cancelling preserved the report. An existing SheepDisk.txt remained unchanged. Retrying in an empty fixture directory cleared the inbox and produced the exact 16 expected rows (5,643,238 data and 47,498 resource bytes). The guest acknowledged powerdown. Folder choices were simulated by the acceptance build. The production OS picker and physical hardware have not been tested.

The live run and isolated runner are under `~/Developer/SheepLab/NativeDisk/Wrapper/Desktop/` (see README.md and final/artifacts). The sibling `Wrapper/index.html` compares the original and compact layouts and shows the packaged Settings flow.
