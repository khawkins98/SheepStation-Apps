# SheepStation Apps

Build PowerPC applications for classic Mac OS 9.2 in this private workspace.
Run a rehearsal with CueSheet, edit a file in [SheepEdit](docs/family.md#sheepedit)
or [investigate disk usage](docs/investigations.md) across three apps.

- **Try the apps.** [Install the suite](#install-the-suite) on a disposable
  Mac OS 9.2.2 guest, then pick a task in the [family guide](docs/family.md#first-use).
  If someone sent you a build, [verify it first](#verify-and-develop).
- **Build your first app.** The [SheepKit tutorial](docs/first-app.md)
  takes you from a fresh clone to a working counter and verified disc
  without building the suite.
- **Change an app.** [Choose a build and test plan](docs/start-here.md)
  and follow the [contribution workflow](CONTRIBUTING.md).

## Build and test

On macOS install Git, Make, host C and C++ compilers, Python 3.10 or later,
hfsutils and Docker with linux/amd64 support. Start Docker. From the root
of an authorized Apps checkout, fetch the [pinned Retro68 compiler](tools/retro68.lock)
and check the host.

```sh
docker pull --platform linux/amd64 "$(cat tools/retro68.lock)"
make doctor
make test
```

The first pull needs network access. Compilation runs with container
networking disabled. Standard builds need no SheepLab tree, host share,
CodeWarrior or artwork checkout. Stop if a check fails. An older image
can survive a failed build.

## Install the suite

After the [host checks](#build-and-test), build the standard installer.
Supply your own installed Mac OS 9.2.2 guest and private writable disk.
Never mount a guest disk on the host or share a writable image.

```sh
make setup
python3 tests/suite.py out/setup --negative
```

1. Attach `out/setup/Suite.dsk` as read-only optical media.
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

Attach the disc as read-only optical media. Copy **Applications** from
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

1. Attach `out/CueSheet.dsk` as read-only optical media in a disposable
   Mac OS 9.2.2 guest. Copy **CueSheet Media → Rehearsal** to a private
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

For a transferred build, obtain the SHA-256 of **manifest.json** independently
from a trusted builder. Keep the whole output directory. Replace `DIGEST`
with that value and run the matching check before attaching the image.

| Build | Command |
| --- | --- |
| CueSheet alone | `python3 tools/verify.py out --pin DIGEST` |
| Installer | `python3 tests/suite.py out/setup --pin DIGEST` |
| Drag-copy suite | `python3 tests/suite.py out/suite --pin DIGEST` |

For PressView editions substitute `out/setup-extended` or `out/extended`.
Unpinned checks detect accidental changes against a local manifest.
They cannot authenticate a download.

Use [offline guest tests](docs/guest-test.md) to check playback and
[regression checks](docs/regression.md#host-checks) to compare clean builds.
Keep work on feature branches until explicit approval for a squash merge.
These instructions do not authorize a public release.
