# Finder artwork

The 15 applications ship compact Rez sources in Apps. The editable procedural designs and 36 integer-scaled PNG masters including the updater study live in SheepStation-Assets at pinned revision `1ee404dc2e7605b577ff75ea2803615adbd401f8`. Ordinary builds need no LFS download. The project-owned icon designs and their Rez conversions are licensed under [CC BY 4.0](../README.md#license-artwork-and-support).

## Phase 5 shared design language

Use graphite outlines, a soft gray case and a top-left highlight. Keep the sage and blue display accents legible against dark insets. Use warm paper and ochre for parcels. The additional Sheep Update artwork belongs to the standalone prototype. Draw each size separately and check the shape without hue. The two document families use a folded corner. A script uses braces to convey review before execution. A double-click must never run the script.

| Tools | Recognition cue |
| --- | --- |
| SheepDisk, SheepShell, ScriptDeck | Treemap drive, prompt with cursor, stacked code cards |
| SheepMonitor, CueSheet | Pulse on a CRT stand, waveform with faders |
| SheepCommander, SheepArchive, SheepPkg | Paired panes, zipper, checked package |
| SheepFetch, TimeCapsule | Arrow landing in a tray, reverse clock |
| SheepEdit, Scout, WaveDeck | Pencil, lens, linked musical notes |
| PressCheck, PressView | Color strip with check or eye |

[SheepKit](../kit/SheepKit/Platinum.h) draws the small application resource beside Geneva bold at 16 points, stepping down to 14 or 12 when a native control or status field needs the space. The left edge is 14 pixels, the badge is 16 pixels square and the text starts at 38. Leave at least six pixels before the next field. If the badge cannot be plotted, the title takes its place. Keep native controls and Appearance colors for the surrounding surface. Search, playback and the optional Classic SDK comparison retain their specialized layouts. Use Sort for ordering, Save for a document and Export for a derived report. Use ellipses for commands that need further input.

## Ownership and checks

The [catalog](../tools/artwork.py) lists creator codes. Each application registers APPL at family 128. Only CueSheet (CuSh/CuLs) and ScriptDeck (ScD1/scpt) add a document at 129. Generic TEXT, WAVE and binary data retain their existing handling. ShA1/Shp1 archives are inputs for explicit verification and restoration. SheepArchive has no Finder open handler, so no document claim is added. The two Vault fixtures are package data. No package is assigned a double-click install action.

Both sizes carry mono image and mask, 4-bit and 8-bit resources. Packaging checks registration flags, bytes and fork preservation on import. The independent suite check also parses the bundle mapping and checks mask sizes and coverage. Finder registration depends on the Desktop database, so review on fresh writable copies after ejecting the installer.

## Platinum palette study

The live control panel study uses a silver face, a one-pixel outline and a recessed lower switch. This detail belongs to control panels. Ordinary apps retain their own silhouettes. The original drawing and separate 16-pixel interpretation live in the Assets checkout. The Sheep Update preview is built separately.

The palette also supports `gray-e` through `gray-1` for the ten intermediate grays missing from the regular RGB cube. Their descending order is `edba875421`. The conversion uses system indices 245 through 254. Black is 255. White and masked-out pixels can both have index zero, so preserve the independent mask. Review highlights on light and dark grounds. Run `python3 tests/icon_palette.py` to check this mapping.

[Reference collection](https://github.com/bearz314/MacOS9-icons/tree/master/png) for materials and lighting. Source artwork is independently drawn. No reference PNG is part of the build.

## Reproduce the local LFS trial

Use this same revision for the managed catalog illustrations. Point ASSETS_SOURCE at a local Assets checkout with the pinned commit and LFS objects.

```sh
trial=$(mktemp -d)
GIT_LFS_SKIP_SMUDGE=1 git clone --no-local --no-checkout "${ASSETS_SOURCE:?Set the local Assets path}" "$trial/art"
GIT_LFS_SKIP_SMUDGE=1 git -C "$trial/art" checkout --detach 1ee404dc2e7605b577ff75ea2803615adbd401f8
git -C "$trial/art" lfs pull --include='masters/SheepDisk/**' --exclude=''
python3 tools/artwork.py --assets "$trial/art" --check SheepDisk
git -C "$trial/art" lfs pull
git -C "$trial/art" lfs fsck
for app in $(python3 -B -c "from tools.artwork import CATALOG; print(*CATALOG)"); do
  python3 tools/artwork.py --assets "$trial/art" --check "$app" || exit 1
done
python3 "$trial/art/tools/sheet.py" "$trial/sheet"
```

The pointer-only check rejected the missing SheepDisk master. Selective pull then passed and all 15 outputs matched after full local fetch. Check both sheet pages against light and dark backgrounds at native and double size. A fresh hosted clone also fetched just the two SheepDisk masters, then passed a full LFS check and all 15 conversions. Hosted transfer costs remain unmeasured.

Edit tools/family.py or tools/draw.py in Assets. Regenerate with tools/draw.py, review, commit, and update the pin here and in the converter. Omit `--check` to rewrite an application's Icons.r. Run `make suite` and optionally `make extended` in clean clones. Compare packages with the [regression guide](regression.md).

## Earlier candidate and evidence

The app sources are at `e812953bc6f367494d83f9e82bf554b394a4eddf`. The two-clone default regression passed at `95d16cf658e6c889ffcded176dde13ccce9b76a1`, which adds stricter checks only. The local evidence root is `~/Developer/SheepLab/Family`. Keep it outside source control.

| Local directory | SHA-256 of manifest.json |
| --- | --- |
| Candidate/out/suite | `ca6d9bc9957a119d7a7f3d6b611baeabf55d1c309c472906397d9e52554915c5` |
| Candidate/out/extended | `a96364c8b039381ce6c82871d56e45c40254ff1d5625de0b24e219c0663f46b2` |
| Test/out/extended | `e743e685c1fd64d42521b72f67d1abf84199746cdd3e1a09b85d7a4b75d47c4b` |

The guests used Test, assembled from the 14 candidate binaries plus the preceding build of PressView while the clean extended build ran. The two extended images differ in filesystem bytes. The comparison in check15.log confirmed matching application forks, creator codes and Finder flags across all 15 entries. The standalone candidate builds passed integrity and negative checks.

### Finder review

Open `index.html` in the evidence root for two contact sheets and 12 paired captures. The 32 and 16 pixel grids were inspected on light and dark grounds in color and mono. Four-bit data is checked in the binaries but was not tested on a four-bit display.

Use separate disposable clones of Night Lab and Onyx, 256 MiB, Mac OS 9.2.2, ROM v02.28, 1024 by 768 at 32 bits, optical media only for import, no network or shared folder. Copy Applications to an empty desktop location, eject the disc and use Finder's View menu for each layout. Both appearances showed the family in icon and list views. CueSheet lives one level down in Player. Onyx kept its native window chrome, dark controls and light titles. Fixed content, including the navy shell and white cue list, retained its own palette. Disabled controls were dimmer in Onyx.

1. Launch SheepDisk from Applications. Both scans found 24 entries, zero skips or unknowns and 6,323,187 logical bytes. Command-T switched to name order and Right selected Cues. The title and Sort control remained distinct.
2. In ScriptDeck use Command-E, quit and double-click Answer.scpt. Both systems selected it without running. Command-R returned 42.
3. In Player open CueSheet and use Command-S to save Rehearsal to the desktop. Quit and double-click its folded waveform icon. Both copies reopened three cues with Bell.wav armed. The native Save dialog followed the current appearance.
4. Launch SheepShell, type `du` without a mouse click and press Return. Command-I opened SheepDisk with the measured 31-entry tree including those seven scripts and 6,326,243 bytes.

Both runs ended in authenticated guest powerdown without a timeout. These tests cover four running applications and Finder registration on the two guest volumes. They leave the other windows, physical PowerPC Macs, lower color depths, alternative fonts and further themes unmeasured. Keep existing application-specific regression checks in place.

## Finder CD icons

[Volume artwork](../tools/volume_icon.py) is drawn directly on the 32 and
16 pixel Finder grids at build time. The silver surface is shared. Sheep
Apps carries the sheep, Sheep Updates has a sage arrow, Sheep Depot a
parcel, CueSheet Media a note, and System Profile and Sheep Workshop a
wrench. These volume labels do not change the applications' own icons.

Each fresh volume gets one invisible file named `Icon` followed by a
carriage return. Its resource fork holds the six classic color and mask
resources at ID -16455. The volume root needs kHasCustomIcon in its folder
Finder flags. Without that flag Finder showed a generic CD in the Platinum
trial. The invisible file stays outside the installer payload.

Run `python3 tests/volume_icons.py` for the six resource types and both
sizes. The media tests also check the root flag, file identity, invisibility
and exact resource fork in each final disc. When artwork changes, refresh
the private whole-disc pin from the completed image. Application package
hashes and the feed catalog checksum do not cover the volume icon.
