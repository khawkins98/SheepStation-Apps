# SheepStation Apps

Build PowerPC applications for classic Mac OS 9.2.
Run a rehearsal with CueSheet, edit a file in [SheepEdit](docs/family.md#sheepedit)
or [investigate disk usage](docs/investigations.md) across three apps.

- **Try the apps.** [Install the suite](#install-the-suite) on a disposable
  Mac OS 9.2.2 guest, then pick a task in the [family guide](docs/family.md#first-use).
  If someone sent you a build, [verify it first](#verify-and-develop).
- **Play [Harbor Watch](docs/harbor-watch.md).** Repair lighthouse walls and
  sink enemy ships in a standalone game for Mac OS 9 or your browser.
- **Try a photo editing experiment.** [NativePhoto](docs/native-photo.md) blends JPEG, PNG
  and BMP images and saves a full-resolution copy on the PowerPC. Use it only on pictures you trust.
- **Build your first app.** The [SheepKit tutorial](docs/first-app.md)
  takes you from a fresh clone to a working counter and verified disc
  without building the suite.
- **Change an app.** [Try a small CueSheet edit](docs/start-here.md#try-a-cuesheet-edit)
  and follow the [contribution workflow](CONTRIBUTING.md).

[SheepDisk](docs/family.md#sheepdisk) shows how much space each file uses.
Select PressView and compare the two bars in the inspector. It accounts
for 27% of the folder’s data bytes and 11% of its resource bytes.

![SheepDisk sorted by resource fork with PressView selected and both shares in the inspector](https://media.allaboutken.com/n/sheepstation/apps/sheepdisk-forks.png)

## Build and test

On macOS install Git, Make, host C and C++ compilers, Python 3.10 or later,
hfsutils and Docker with linux/amd64 support. Start Docker. From the root
of an Apps checkout, build the [pinned Retro68 fork](tools/retro68.lock)
and check the host.

```sh
make toolchain
make doctor
make test
```

The first toolchain build needs network access and can take several hours.
It builds the [Retro68 fork](https://github.com/khawkins98/Retro68) locally
with its pinned Multiversal submodule. The tag in the lock names a source
commit. Subsequent runs reuse a local linux/amd64 image with matching source
and revision labels. Application builds run with container networking disabled. Standard builds need no SheepLab tree, host share,
CodeWarrior or artwork checkout. If Docker is down, you can still run
`make test` with the host tools or [verify a received build](#verify-and-develop).
Start Docker and repeat the checks before compiling. Stop on any build
failure. An older image can survive a failed build.

### Insert a disc in SheepStation

Need a guest? [Install SheepStation](https://github.com/khawkins98/SheepStation#install)
and [create a disposable Mac](https://github.com/khawkins98/SheepStation/blob/main/SheepStation/README.md#create-your-first-vm)
with your own Mac OS 9.2.2 media.

Keep guest networking and shared folders off. At Finder, use SheepStation’s
**Devices → Optical Drive → Insert Disc…** to select the verified `.dsk`.
Never mount guest disks on the host or share a writable image.

To [eject or swap discs](https://github.com/khawkins98/SheepStation/blob/main/SheepStation/README.md#use-a-disc-after-installation),
quit apps running from the disc, select it in Finder and press Command-Y.
Wait for the icon to disappear and the host drive to show empty.

## Install the suite

After the [host checks](#build-and-test), build the standard installer.

```sh
make setup
python3 tests/suite.py out/setup --negative
```

1. [Insert](#insert-a-disc-in-sheepstation) `out/setup/Suite.dsk`.
   Open **Sheep Apps → Install Sheep Apps**.
2. **Choose** a writable parent folder. **Install** creates **Sheep
   Applications** there. Choose **Verify**, then **Show in Finder**.
3. Quit the installer and eject the disc. Open **Sheep Applications →
   Player → CueSheet**. Press Return to play Bell and arm Crossfade.
   Escape stops playback.

See [setup](docs/setup.md) for cancellation, recovery and the PressView
edition. The standard suite includes [manual package management](docs/depot.md).
For Discover and the Software Update shortcut, build the separate
[managed disc](docs/start-here.md#managed-updates).

## Build the drag-copy suite

To skip the installer, run `make suite` after the [host checks](#build-and-test).
Use `out/suite/Suite.dsk`. To include [PressView](docs/family.md#pressview),
follow the [extended build](docs/start-here.md#add-pressview) instead.

[Insert the disc](#insert-a-disc-in-sheepstation). Copy **Applications** from
**Sheep Apps** into an empty location on a disposable writable disk.
Never replace a system Applications folder. Eject the disc. Keep **Player**
beside **Cues** and **TimeCapsule** beside **Vault**.

## Install CueSheet alone

After the [host checks](#build-and-test), build and verify the rehearsal disc.

```sh
make package
make verify
python3 tests/corruption.py
```

1. [Insert](#insert-a-disc-in-sheepstation) `out/CueSheet.dsk`. Copy **CueSheet Media → Rehearsal** to a private
   writable disk. Keep **Player** and **Cues** together.
2. Eject the disc. Open **Rehearsal → Player → CueSheet**. Press Return
   to play Bell. Command-E edits the next note. Return finishes editing
   and Escape stops playback.
3. Move the armed cue with Command-U or Command-J. Save a new copy with
   Command-S and reopen it with Command-O. Scores store paths and notes.
   Keep the audio files available or use Command-L to relink a missing sound.

The separate `out/CueSheet.bin` contains the program in MacBinary format.
It needs the matching **Cues** folder for the demo. Avoid moving a bare
classic app through a filesystem that drops its resource fork.

## Verify and develop

Ask for the complete output directory, the Apps commit and an independent
SHA-256 of **manifest.json** from a trusted builder. A disc alone is
insufficient. Use Python 3.10+ in a trusted checkout at that commit
(`git rev-parse HEAD`). No Docker or SDK is needed. Substitute the received
path and trusted digest below. Stop on any error.

| Build | Command |
| --- | --- |
| CueSheet alone | `python3 tools/verify.py out --pin DIGEST` |
| Installer | `python3 tests/suite.py out/setup --pin DIGEST` |
| Drag-copy suite | `python3 tests/suite.py out/suite --pin DIGEST` |
| Installer with PressView | `python3 tests/suite.py out/setup-extended --pin DIGEST` |
| Drag-copy with PressView | `python3 tests/suite.py out/extended --pin DIGEST` |

Expect **Verified manifest** for CueSheet or **14 verified apps** for a
standard suite. For PressView require **15 verified apps** and keep
`SDK-LICENSE`. The suite check rejects extra entries, even `.DS_Store`.
If the inventory differs, get a clean copy. An unpinned check alone
cannot authenticate a download.

Check `revision` in the verified manifest against the builder's commit.
The verifier does not compare your checkout. If they differ or `dirty`
is true, request a clean matching build before relying on it.

A suite with an `installer`
entry uses [Install Sheep Apps](docs/setup.md#in-mac-os-9). Otherwise
[copy Applications](#build-the-drag-copy-suite) from the received
`Suite.dsk`. Skip the build commands. With PressView, try
[creating and opening a report](docs/family.md#print-handoff).

Use [offline guest tests](docs/guest-test.md) to check playback and
[regression checks](docs/regression.md#host-checks) to compare clean builds.
Keep work on feature branches until explicit approval for a squash merge.
These instructions do not authorize a public release.

## License, artwork and support

Copyright 2026 Ken Hawkins and the SheepStation contributors. Project-owned
source code is licensed under the GNU General Public License, version 2 or,
at your option, any later version. See [LICENSE](LICENSE). Third-party code
retains its own terms. PressView uses Classic SDK and Yoga. See their
[license notices](apps/PressView/SDK-LICENSE). NativePhoto adapts
[PhotoCraft](https://github.com/storytold/photocraft) blending code
([MIT notice](examples/NativePhoto/LICENSE-MIT)) and builds with Sean Barrett's
[stb](https://github.com/nothings/stb) image headers
([notice](examples/NativePhoto/LICENSE-STB)).

The original application, document and volume icon artwork, including the
Rez resources that encode it, is licensed under
[Creative Commons Attribution 4.0 International](https://creativecommons.org/licenses/by/4.0/).
Credit “SheepStation project,” link to the license and indicate modifications.
The SheepStation name and logo are trademarks of Ken Hawkins. The artwork
license grants no trademark rights.

The software is provided as is, without warranty. You assume the risk of
using it. The GPL limits liability as described in sections 11 and 12,
subject to applicable law. Support is voluntary and comes with no promised
response or fix.
