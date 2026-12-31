# Guest tools for SheepStation

[guest-tools/](../guest-tools) holds programs that ship on SheepStation's Guest
Tools disc. They are separate from the application suite. SheepStation keeps
the setup wizard, the disc builder and the list of approved fork hashes.

| Program | Source |
| --- | --- |
| Guest System Report | [guest_system_report.c](../guest-tools/guest_system_report.c) |
| Network Check | [network_check.c](../guest-tools/network_check.c) |
| Set Time Zone | [set_time_zone.c](../guest-tools/set_time_zone.c) |
| Shared Folder Helper | [shared_folder_helper.c](../guest-tools/shared_folder_helper.c) |
| Open Start Page | [open_start_page.c](../guest-tools/open_start_page.c) |
| System Preset | [system_preset.c](../guest-tools/system_preset.c) |
| Desktop Setup | [desktop_setup.c](../guest-tools/desktop_setup.c) |
| SheepStation Dock | [sheepstation_dock.c](../guest-tools/sheepstation_dock.c) |

```sh
make guest-tools
```

This starts from an empty build directory, compiles with the
[pinned toolchain](../tools/retro68.lock) and writes `out/guest-tools`.
Commit first: a bundle from uncommitted changes records `"dirty": true`.

## Check a bundle

```sh
python3 -I tools/guest_tools_verify.py out/guest-tools --content-sha256 PIN
```

The verifier uses only the Python standard library. Only a check against a
trusted pin proves that a bundle is complete and is the reviewed one. Without a
pin it shows only that the files agree with `bundle.json`, which could itself
have been rewritten. Neither check authenticates `provenance`: that is what the
builder claimed.

| File | Contents |
| --- | --- |
| `<Program>.bin` | MacBinary, with both dates set to the fixed value SheepStation's disc uses |
| `icons/<tool>_icon.r` | The icon source, which SheepStation's setup wizard also draws |
| `NOTICE.txt` | Licence notices for the code linked into the programs |
| `bundle.json` | Schema `sheepstation-guest-apps/1`: fork and file hashes, the shared header version and hashes, the content hash, and provenance |

`content_sha256` covers every `bundle.json` field except itself and
`provenance`. SheepStation pins it, so the same bytes built from a squash merge
keep the same pin.

## Change a program

1. Edit it in [guest-tools/](../guest-tools). Icons are inlined by
   [CMake](../guest-tools/CMakeLists.txt), so an icon edit alone rebuilds the program.
2. Run `make test` and `make test-guest-tools`. The second needs Docker and
   takes about a minute. It compares two clean builds and edits an icon in place.
3. Run `make guest-tools` on a clean commit. Give SheepStation the new
   `content_sha256` and commit for its
   `SheepShaver/tools/guest-tools/guest-apps.lock.json`. Also update the changed
   fork hashes in `SheepShaver/tools/guest-tools-launcher/forks.json` there:
   that list is reviewed separately. Record the guest checks separately.

To add a program, extend [CMake](../guest-tools/CMakeLists.txt) and
`PROGRAMS` in [guest_tools.py](../tools/guest_tools.py). Raise `VERSION` there
once SheepStation has shipped the current one.
Its date must equal the entry in SheepStation's
`SheepShaver/tools/core/make-guest-tools-disc.py`.

The bundler has two limits to allow for:

- It stops if the toolchain changes or a program links a library that
  [NOTICE.txt](../guest-tools/NOTICE.txt) does not cover. It checks libraries,
  not their individual members. If a program starts to use another libc
  function, check by hand whether that member needs its own notice.
- The `dirty` flag relies on `git status`. It does not detect changes
  deliberately hidden from Git, such as files marked `assume-unchanged`.

## Host Time Zone

SheepStation writes this file beside Set Time Zone. After the header
`SHEEPSTATION-TIMEZONE/1` it holds `GMT_OFFSET_SECONDS`, `DST` and `TZ_NAME`. It
may add `LATITUDE_SECONDS` and `LONGITUDE_SECONDS`, both or neither: the zone's
reference city in signed arc seconds, north and east positive. Set Time Zone
stores that city only on a Mac that has no location yet.

## Shared headers

SheepStation owns the headers in [kit/GuestTools](../kit/GuestTools). They hold
the host signature, the host call opcode, the common Toolbox helpers and the
restart request that the setup wizard answers. In shared headers v3,
`gt_find_app` (used by `Open Start Page`) skips ejected volumes via
`gt_is_ejected` in `guest_tools_common.h` so Mac OS does not prompt to reinsert
an ejected disc.
`make test` checks the copies and looks for duplicated values. Never edit the
copies. Change them in SheepStation, raise the version there, then sync a commit.

```sh
python3 tools/guest_contract.py --sync /path/to/SheepStation --commit REVISION
```

[SheepHybrid](../kit/SheepHybrid) is exported as a standalone SDK, so it keeps
its own opcode literal. The same check compares it with the shared value.
