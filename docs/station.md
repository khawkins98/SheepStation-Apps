# Earlier shared-folder disk publisher

For the latest prototype start with [native disk information and report delivery](native-station.md). This page describes the earlier fallback and its original binaries.

In SheepShell type `station` to see the host's ATA image description, when available, followed by the normal local volume table. Run `du`, then Command-I to open that tree in SheepDisk. In SheepDisk, File > Station Disk Info (Command-I) refreshes the notice beneath the map. A new query replaces the previous notice. Shell history and already displayed notices can retain past results. Command-S in SheepDisk saves the local report without including the host notice.

The host describes one explicitly configured ATA image. Its file length can differ from HFS capacity, physical space occupied or space left on the host. A mounted image can contain multiple volumes. This feature makes no association between a selected folder and a particular backing file. It leaves snapshots, sorting, scans and local reports independent of the publisher.

## Run the optional publisher

This first version targets an owned SheepStation test slot on macOS and requires no emulator patch. The ordinary desktop wrapper does not start it. Use a disposable guest disk and a new private empty share, outside the folder containing the disk. Existing ExtFS provides a **writable** guest share. The two apps only read the published record. Use trusted guests and keep personal files outside the share.

1. Create a fresh private directory with `mktemp -d`. Set the owned guest's `extfs` preference to that absolute, resolved directory. Use a distinct prefs filename for each appearance. Leave networking and clipboard integration off. Use an explicit profile, unique label and a dedicated, already cloned image in NS_M18_ATA_IMAGE. The helper deliberately rejects the slot wrapper's additional automatic clone mode.
2. Start the guest. Install the suite into an empty location, eject the disc and run `station` before starting the helper. Confirm the local table is usable.
3. In the Apps checkout set LEASE to the owned live slot's lease, OWNER to its label, IMAGE to the disposable image, SHARE to its dedicated directory and PERMIT to a new host-only path in a private directory outside the share. Keep the helper in the foreground.

```sh
python3 tools/station.py --lease "$LEASE" --owner "$OWNER" \
  --image "$IMAGE" --share "$SHARE" --permit "$PERMIT" --label Studio-ATA
```

4. Query again. The default response with no permit is disabled. To enable the publisher in another terminal, with the same PERMIT setting, use `(umask 077; printf 'disk-info-v1\n' > "$PERMIT")` for the newly reserved path. Rename the permit out of the way to revoke. Wait one two-second publication interval before querying. Stop with Control-C before shutting down the guest. Retire the permit after testing because it remains valid on restart at the same path.

The [publisher](../tools/station.py) checks the active lease, explicitly supplied image and operator label. It checks the configured share on entry and rechecks the live session, directory identity, image identity and grant on each publication. It publishes only a caller-selected short label and file length with protocol fields. The guest supplies no input to the host helper. No host command, automatic export, socket listener or file import is provided.

## Protocol and limits

[SheepKit](../kit/SheepKit/Station.h) uses the constants in SheepStation's [shared gt_host_guard.h](guest-tools.md#shared-headers) for its short-circuit check of SHST and Baah at logical 0x2860 and 0x2864. Either missing word skips discovery. The guest issues no emulator-specific opcodes. Older hosts without the optional file require no new dispatch behavior. The versioned record lives at `Unix:Station Disk`. The host replaces it atomically. The guest opens it twice on demand and requires matching records and both signatures. A refresh between reads may cause a retry notice.

| Offset | Bytes | Meaning |
| --- | --- | --- |
| 0 | 4 | SSDI |
| 4 | 1 | Version 1 |
| 5 | 1 | 1 permits disk info, 0 withholds the payload |
| 6 | 2 | Reserved zero |
| 8 | 4 | Big-endian Mac local seconds since 1904 |
| 12 | 16 | ASCII letters, digits, hyphen or underscore, zero padded |
| 28 | 20 | Positive decimal byte length up to unsigned 64-bit, zero padded |

A granted record more than ten seconds away from the guest clock is rejected. Pinned clocks, time-zone differences and suspension can suppress results. Withdrawal stops future publication after the refresh interval and cannot recall data already shown. An abrupt exit can leave a stale file, which blocks publisher restart until the operator uses a fresh share or reviews the old record. The guest can modify its own share, so these descriptions are advisory. Never use them for authorization, destructive disk operations or trustworthy device identification.

## Evidence

Local evidence is in `~/Developer/SheepLab/Station/index.html` with 23 guest captures. The packaged guest code and two-clone default regression are at `79c3a76376a326fd60184e230358eee5d349c4df`. The Onyx run also exercised the stricter host grant and share checks at `0bad1ee`. The host helper is separate from the distribution images.

| Package under Build/out | SHA-256 of manifest.json |
| --- | --- |
| suite | `70fed3a47bcd1e51019555ad33e63e809057a1b00c10c5454ec2742da3b8bd12` |
| extended | `d31486cc3e1f70fb8064407fcce17d999caad6d466b2a5f62213fabbcf9300b4` |

Both inventories passed fork, Finder registration and corruption checks. The default image was exercised on disposable Mac OS 9.2.2 guests, ROM v02.28, 256 MiB, 1024 by 768, offline. Each guest used its own 2,147,483,648-byte ATA image. Both appearances showed absence, denial, grant, withdrawal, publisher exit, successful local save and recovery. The map retained 22 entries and 5,682,286 bytes (5,634,788 data plus 47,498 resource). Onyx rejected a five-minute-old record and version 2. Platinum rebooted with ExtFS disabled, repeated the handoff and opened the saved 16-row report in SimpleText. All three final sessions ended in authenticated powerdown.

The first development run returned a clock error from ReadDateTime. The fixed build reads the low-memory system clock. A separate Onyx launch failed before emulation because two disposable preferences names differed only in case. A separate Onyx.prefs fixed this. The [host harness](../tests/station.c) simulates absent and partial signatures, changes and disappearance between reads. [Publisher tests](../tests/station.py) cover the wire format, unrelated leases, file replacement and grant checks. No physical PowerPC, historical emulator binary, multi-disk mapping or adversarial guest was tested.
