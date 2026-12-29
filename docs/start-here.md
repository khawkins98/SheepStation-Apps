# Start here for classic application development

For a first utility, [build SheepCount](first-app.md). For an existing
app, try its [first task](family.md#first-use) before changing it.
[Identify your checkout](#1-identify-the-source), [choose the build](#2-choose-one-delivery-path),
then [test the change](#3-change-one-thing-and-prove-it) and
[record the result](#4-leave-the-next-person-a-record).

## 1. Identify the source

Check each candidate directory before building. A checkout named Apps
may point at a different branch or repository.

```sh
git remote get-url origin
git rev-parse --show-toplevel
git worktree list
git status -sb
git rev-parse HEAD
```

For new work in the [Apps repository](https://github.com/khawkins98/SheepStation-Apps),
fetch `origin/main` and branch from it in your own checkout. Never switch
somebody else's worktree. Verify a reviewed commit in a fresh branch or
detached checkout. For a release, use a fresh clone at the approved revision.

| Repository | What belongs there |
| --- | --- |
| SheepStation-Apps (here) | PowerPC sources, [SheepKit](../kit/SheepKit), generated Rez resources, host tests, packaging and guest procedures |
| [SheepStation-Assets](https://github.com/khawkins98/SheepStation-Assets) | Editable artwork and LFS previews. Follow the [pin and materialization steps](artwork.md#reproduce-the-local-lfs-trial) for art or managed builds |
| [SheepStation](https://github.com/khawkins98/SheepStation) | Emulator, host integration and guest launch tools. Consult its own onboarding before changing it |

Ordinary Apps builds need only this checkout. See [development conventions](development.md)
for library choices and optional tools.

## 2. Choose one delivery path

Run the [host checks](../README.md#build-and-test) from the Apps root.
Use a fresh output tree for release claims and preserve earlier candidates
separately. The [standard suite](../tools/suite.py) includes the manual SheepPkg utility.

| Goal | Build | Output and next step |
| --- | --- | --- |
| First utility | `make first-app` | [Inspect SheepCount and both forks](first-app.md#get-a-working-build) |
| First utility with native Rust | `make first-app-rust` | [Verify SheepCountRust target, forks, and receipt](rust-ppc.md) |
| CueSheet with rehearsal clips | `make package` | [Verify and copy Rehearsal](../README.md#install-cuesheet-alone) from `out/CueSheet.dsk` |
| Install the suite | `make setup` | [Install and verify](setup.md) from `out/setup/Suite.dsk` |
| Copy the suite in Finder | `make suite` | [Copy Applications](../README.md#build-the-drag-copy-suite) from `out/suite/Suite.dsk` |
| Include PressView | [Supply Swift and Classic SDK](#add-pressview) | Choose the [installer](setup.md#on-the-host) or [drag-copy disc](#add-pressview) |
| Managed updates | [Supply the SDK and artwork](#managed-updates) | [Try Discover and Sheep Update](updates.md#try-it-on-a-disposable-mac) |
| Programs for SheepStation's Guest Tools disc | `make guest-tools` | [Check the bundle](guest-tools.md) in `out/guest-tools` |
| Compare two clean builds | `make regression` on a clean commit | [Check CueSheet, suite and installer](regression.md#host-checks). Test SDK and managed builds separately |

For a private Mac with locally supplied Apple archives, [Sheep Workshop](system-profile.md#one-private-disc-for-apps-and-system-updates)
combines application setup and optional runtime tools on one disc.

### Add PressView

Install Swift and use a local Git checkout of [Classic SDK](https://github.com/mathieutozer/classic-sdk)
containing the [locked revision](../tools/classic-sdk.lock). The
[build script](../tools/pressview.sh) extracts that commit, patches a
temporary copy and generates the interface with Swift.

For the installer use [setup-extended](setup.md#on-the-host). For a
drag-copy disc, run these commands and [copy the suite](../README.md#build-the-drag-copy-suite)
from `out/extended/Suite.dsk`.

```sh
CLASSIC_SDK=/path/to/classic-sdk make extended
python3 tests/suite.py out/extended
```

Export a report from PressCheck. In [PressView](family.md#pressview),
choose Open and use Next Page for rows beyond 32. Favorites last until
you open another valid report or quit.

### Managed updates

The [update disc](updates.md) adds the Sheep Update launcher beside SheepPkg.
Start with the [PressView prerequisites](#add-pressview) and an empty
build directory. Set `CLASSIC_SDK` explicitly to avoid reusing an old binary.
Point `SHEEP_PREVIEWS` at the materialized previews from the
[specified Assets revision](updates.md#try-it-on-a-disposable-mac).
Use that Assets checkout for the [icon check](artwork.md#reproduce-the-local-lfs-trial) too.

```sh
export CLASSIC_SDK=/path/to/classic-sdk
export SHEEP_PREVIEWS=/path/to/SheepStation-Assets/previews
git -C "$CLASSIC_SDK" cat-file -e "$(cat tools/classic-sdk.lock)^{commit}"
make update-disc
python3 -B tests/update_feed.py
shasum -a 256 "build/update-trial/Sheep Updates.dsk" build/update-trial/updates/catalog.json
```

Record the image digest and the catalog digest separately. The catalog hash
in a delivery filename identifies the catalog. It cannot verify the disc.

## 3. Change one thing and prove it

### Try a CueSheet edit

1. On your [own branch](#1-identify-the-source), [package and try the
   rehearsal](../README.md#install-cuesheet-alone) once before editing.
   Bell starts with “House lights to half.” Keep this copy for comparison.
2. In [CueSheet.c](../apps/CueSheet/CueSheet.c), find `House lights to half.`
   in `initial` and change just those words to `Dim the house lights.`
   Leave the WAV path and `\t` separator intact.
3. Run `make test`. The [score fixtures](../tests/fixtures.c) exercise
   parsing with separate data. They cannot prove your text appeared.
   Run `make package && make verify && python3 tests/corruption.py`.
   Record the new manifest digest. Verification alone can check an old disc.
4. Quit CueSheet and copy the new Rehearsal folder into a different empty
   folder in the guest. Eject the disc and open the new copy directly.
   Check Bell's note before pressing Return. During playback, open Stage
   Monitor with Command-M if hidden. It should still show the new Bell
   note while the editor advances to Crossfade with Hold off.
   Opening an old score will load its saved notes instead.

For this rehearsal you can stop after the visual check. [Audio capture](guest-test.md)
is a separate test. Undo your practice edit before preparing a contribution.

### Choose checks for a contribution

| Change | Start here |
| --- | --- |
| New app or shared behavior | [Development conventions](development.md#boundaries) and [migration checklist](regression.md#application-migration) |
| Window or control | [Mac OS 9 principles](mac-os-9-design.md), [design system](application-design.md) and [classic Mac checks and manuals](classic-practice.md) |
| Interactive view | [Native command state](classic-practice.md#make-the-next-action-obvious) and [gesture and redraw checks](classic-practice.md#locate-the-failure-in-a-moving-view) |
| Local Apple Events | [Record view changes](recordable-views.md) or [replay a disk investigation](recordable-disk.md). Neither needs a host bridge |
| Optional host features | [SheepStation disk information](native-station.md) and [QEMU fallback checks](qemu.md) |

Choose [review skills](classic-practice.md#when-to-use-a-skill) for the
failure you want to catch.

1. Write down the user action, expected result and the failure to reproduce.
   Prefer a shared fix only when a second caller demonstrates the same need.
2. Run the narrow host test, then `make test`. For a managed change, compare
   the generated catalog with the prior trusted candidate. Preserve the old
   package digest for receipt checks, bump modified releases and account for
   every changed row. Check the linked binary and both forks.
3. Use an owned disposable Mac OS 9.2.2 guest, a private writable disk and
   trusted read-only media. Follow [offline acceptance](guest-test.md) and
   [the regression matrix](regression.md). Start with networking and sharing
   off. Record ROM, screen, appearance, VM policy and sound backend. Never
   attach a writable disk to two guests or mount a guest disk on the host.
4. Test a new installation and an upgrade separately. For an upgrade, follow
   [the replacement procedure](updates.md#native-family-update) and preserve
   Installed. Keep documents outside the application tree. Exercise cancel,
   duplicate, missing input, rollback and relaunch as appropriate.
5. Check the actual outcome. Verify the title on a changed build. After
   shutdown compare both forks, receipts and user documents with the baseline.
   Capture the failure as well as recovery. A simulated sound channel cannot
   establish audible playback. An emulator cannot establish physical Mac support.

## 4. Leave the next person a record

Record the branch and exact source, SDK and artwork commits, commands,
candidate image and catalog hashes, fixture and guest settings, observed
result, failures, recovery, evidence location and unmeasured cases. Include
one next action with a pass condition. Keep originals, runtime installers,
guest images, binaries and private captures outside source control. Link
internal evidence from the private lab index. Never publish a test bundle
or upload media as a side effect of review.

Issue 1 in the original Apps tracker tracks
the first standalone candidate. [SheepStation #111](https://github.com/khawkins98/SheepStation/issues/111)
tracks distribution and integration. A source PR need not close either.

For historical context, the [consolidation](consolidation.md) and
[family review](family-review.md) record earlier decisions. The
[first](candidate-01.md) and [second](candidate-02.md) candidate results
describe only the builds tested then.

## Write safety regression checks

The [ownership guards](../kit/SheepKit/Owned.h) check temporary files and staging directories. A manual catalog change clears the destination. Run these guest checks in addition to the host doubles before release.

| Risk | Where to start | Acceptance test on disposable fixtures |
| --- | --- | --- |
| A temporary file can be replaced while the app yields. Recheck identity before cleanup or rename. | [SheepFetch](../apps/SheepFetch/Fetch.c), [Parcel](../kit/SheepKit/Parcel.h). Compare [Transfer](../kit/SheepKit/Transfer.h) for an ID check. | During a large transfer, rename the temporary file and put an unrelated sentinel at its old name. Exercise cancellation and completion. Neither should delete, modify or publish the sentinel. Check the original volume, parent, object type and file ID before reuse. |
| A staging folder can move between extraction and promotion. | [commitStaged and promote](../kit/SheepKit/Install.h), including cleanup in both installers | Rename the pending folder during extraction and substitute a folder bearing the original name. Require refusal before promotion, unchanged active and previous installations, and intact replacements. Check both manual and managed flows. |
| A manually chosen catalog needs an explicit target. The Command-H path already selects Manual Apps. | [Advanced and Sources](../updates/Update.c), [manual commands](../apps/SheepPkg/Packages.c) | Open an external catalog by each route. Try a higher version with the same creator. Require an isolated default or explicit target choice before installation. Verify the managed receipt, application and backup stay unchanged. |

For wrapper integration, distinguish older standalone updater media from the
current [launcher](../updates/Launcher.c). The latter needs a matching sibling
SheepPkg. Exercise missing and mismatched managers as well as a complete
image before enabling that path for users.

### Manual package identity

Verify remembers the digest for that row until the catalog is rebuilt. After a refresh, target change or catalog change, verify again. Direct manual installs remain available for trusted local media. To test, verify a package and then replace it with a valid package having the same header and fork lengths but different contents and a recomputed trailer. Install must report a checksum mismatch, remove its own staging files and preserve both existing versions. Restore the original and retry without refreshing. The unchanged package should install.
