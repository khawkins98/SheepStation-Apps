# SheepStation Apps

A private workspace for PowerPC applications targeting classic Mac OS 9.2.

- **Build your first app** using the [SheepKit tutorial](docs/first-app.md). Make a working counter and a verified disc without building the suite.
- **Change an existing app** using the [developer guide](docs/start-here.md), [conventions](docs/development.md) and [contribution workflow](CONTRIBUTING.md).
- **Design a feature** with the [SheepStation design system](docs/application-design.md) and [Mac OS 9 principles](docs/mac-os-9-design.md).
- **Review a feature** with [classic Mac checks and references](docs/classic-practice.md) for controls, drawing, scripting and file integrity.
- **Try the apps** using the [family guide](docs/family.md) and [installer](docs/setup.md).

The [family](docs/family.md) includes a rehearsal desk, local shell, file tools, automation, print preflight and package management. See the [managed family review](docs/family-review.md) for priorities and the [second candidate results](docs/candidate-02.md) for measured coverage.

Use [Install Sheep Apps](docs/setup.md) to install and verify the whole suite in a new folder. Try [SheepPkg and its Software Update shortcut](docs/updates.md) for discovery, local checks, installation and rollback. Use [Sheep Depot](docs/depot.md) for controlled offline software delivery and rollback.

Try the [disk investigation workflow](docs/investigations.md) across SheepShell, SheepDisk and ScriptDeck. See the [consolidation review](docs/consolidation.md) for tracker status, toolchain decisions and remaining work. Run `make regression` on a clean commit for the [two-build regression pass](docs/regression.md).

[Record view changes](docs/recordable-views.md) in Script Editor, replay a [SheepDisk investigation](docs/recordable-disk.md) or read Monitor and Commander state from ScriptDeck. These commands work locally without a host bridge. The optional [SheepOverview experiment](docs/sheep-overview.md) uses Apple Events to switch documents with participating applications.

## Build and test

On macOS use Git, Make, host C and C++ compilers, Python 3.10 or later, Docker with linux/amd64 support, and hfsutils. The [pinned Retro68 image](tools/retro68.lock) supplies the cross compiler. The first pull needs network access. The compile runs with container networking disabled. The default build needs no SheepLab tree, host share, CodeWarrior installation or artwork checkout. The managed disc also needs artwork and a PressView build.

```sh
docker pull --platform linux/amd64 "$(cat tools/retro68.lock)"
make doctor
make test
make package
make verify
python3 tests/corruption.py
```

[Packaging](tools/package.py) starts from a fresh staging directory and generates three original rehearsal clips. It compares both forks, file type, creator, flags and clip bytes after writing HFS. The [disc wrapper](tools/disc.py) supplies a driver-free partition map for optical media. Build and evidence files stay out of version control.

## Install the suite

Run `make setup` and attach `out/setup/Suite.dsk` as read-only optical media.
Open **Sheep Apps → Install Sheep Apps** and choose **Install**. See the
[setup guide](docs/setup.md) for verification, cancellation, recovery and
the optional 15-app build. For a private test Mac with locally supplied
Apple archives, [Sheep Workshop](docs/system-profile.md#one-private-disc-for-apps-and-system-updates)
combines application setup and the optional runtime tools on one disc.

## Build the drag-copy suite

Run `make suite` for 14 applications. The output is `out/suite/Suite.dsk`. For the 15th application, PressView, install Swift and point CLASSIC_SDK at a local Git checkout of [Classic SDK](https://github.com/mathieutozer/classic-sdk) containing [this commit](tools/classic-sdk.lock). The build extracts that revision into a temporary directory, applies the compatibility patch there and uses Swift to generate the interface. Use a fresh checkout for comparisons.

```sh
CLASSIC_SDK=/path/to/classic-sdk make extended
python3 tests/suite.py out/extended
```

Attach the chosen Suite.dsk as read-only optical media. Copy **Applications** from **Sheep Apps** into an empty location on a disposable writable disk. Avoid replacing a system Applications folder. Eject the disc. Keep Player alongside Cues and TimeCapsule alongside Vault. Launch CueSheet from Player. The [first-use guide](docs/family.md) covers the other tools. For PressView, export a report from PressCheck, choose Open in PressView and use Next Page for rows beyond 32. Favorites last until you open another report or quit.

Each suite directory includes individual MacBinary applications, a manifest and SHA256SUMS. Check with `python3 tests/suite.py out/extended --pin DIGEST` using an independently trusted manifest digest. Add `--compare OTHER/out/extended` to compare clean builds. This checks application payloads and metadata across builds. Dates can change disc hashes. The LFS [artwork workflow](docs/artwork.md) and [SheepStation disk information](docs/native-station.md) are optional.

## Install CueSheet alone

1. Attach `out/CueSheet.dsk` as a read-only optical image to an installed Mac OS 9.2.2 guest.
2. Open **CueSheet Media** and copy the entire **Rehearsal** folder to a writable disk. Keep **Player** and **Cues** together.
3. Eject the disc. Open **Rehearsal → Player → CueSheet**. Press Return to play Bell and arm Crossfade. Command-E selects the next note for editing. Press Return to finish editing and Escape to stop.
4. Command-U or Command-J moves the armed cue. Command-S saves a new copy. Command-O reopens it. Command-L relinks a missing sound. The score stores paths and notes. Keep the referenced audio files available.

The separate `out/CueSheet.bin` contains the program in MacBinary format. It needs the matching Cues folder for the demo. Avoid transporting a bare classic application through a filesystem that drops its resource fork.

## Verify and develop

Use `python3 tools/verify.py out --pin DIGEST` with an independently trusted manifest SHA-256. The unpinned check detects accidental changes relative to the local manifest. It cannot authenticate an external download.

For independent builds, use two clean checkouts of the same commit, run `make package` in each and run `python3 tests/compare.py FIRST/out SECOND/out`. The comparison checks the payload and reports envelope differences, including HFS creation dates.

- [Guest test procedure](docs/guest-test.md)
- [Offline candidate results](docs/candidate-01.md)
- [Design and development notes](docs/development.md)
- [Rollout tracker](https://github.com/khawkins98/SheepStation-Apps/issues/1)

Work stays on feature branches until explicit approval for a squash merge. No public release is implied by these build instructions.
