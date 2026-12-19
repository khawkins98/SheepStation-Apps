# Start here for classic application development

Read the [Mac OS 9 design principles](mac-os-9-design.md) for the behaviors
people expect from a classic Macintosh application.

See the [SheepStation design system](application-design.md) for family conventions and inspector choices.

New to the Toolbox? [Build a first SheepKit application](first-app.md).
For hands-on checks and original Apple manuals, see [Building for the classic Mac](classic-practice.md).
Use this page to pick a build, check a change and leave a reproducible handoff.
The [original consolidation](consolidation.md) and [family review](family-review.md)
are snapshots. Their earlier version numbers and open experiments describe
those builds.

Building an interactive view? Start with [native command state](classic-practice.md#make-the-next-action-obvious)
and [gesture and redraw checks](classic-practice.md#locate-the-failure-in-a-moving-view).
For guidance on [when to use a skill](classic-practice.md#when-to-use-a-skill),
start with the problem you want it to catch.

## 1. Identify the source

Start new work on a branch from freshly fetched `origin/main` in the
private [Apps repository](https://github.com/khawkins98/SheepStation-Apps).
For a release, start from the approved revision in a fresh clone. Check
`git worktree list`, `git status -sb` and `git rev-parse HEAD`. A checkout
named Apps may be on a different branch. Never switch somebody else's worktree.
Use a fresh branch or detached checkout at the reviewed commit for verification.

Identify a checkout with `git remote get-url origin` and
`git rev-parse --show-toplevel`. Run these in each candidate directory
before building. A sibling layout is optional.

| Repository | What belongs there |
| --- | --- |
| SheepStation-Apps (here) | PowerPC sources, [SheepKit](../kit/SheepKit), generated Rez resources, host tests, packaging and guest procedures |
| [SheepStation-Assets](https://github.com/khawkins98/SheepStation-Assets) | Editable artwork and LFS previews. Follow the [pin and materialization steps](artwork.md#reproduce-the-local-lfs-trial) for art or managed builds |
| [SheepStation](https://github.com/khawkins98/SheepStation) | Emulator, host integration and guest launch tools. Consult its own onboarding before changing it |

Ordinary Apps builds need only this checkout. See [development conventions](development.md)
for library choices and optional tools.

## 2. Choose one delivery path

Run the [prerequisite checks](../README.md#build-and-test) first. Use a fresh
output tree before making release claims. Preserve earlier candidates separately.

| Need | From the Apps root | What it exercises |
| --- | --- | --- |
| First utility | [`make first-app`](first-app.md) | SheepKit, one MacBinary and one verified optical image |
| CueSheet | `make doctor`, `make test`, `make package`, `make verify`, then `python3 tests/corruption.py` | Host checks, CueSheet, generated clips and negative packaging tests |
| Standalone tools | `make suite` or `make setup` | 14 applications including the manual SheepPkg, with or without a whole-suite installer |
| Standalone with PressView | `make extended` or `make setup-extended` | 15 applications. Supply Swift and CLASSIC_SDK |
| Managed updates | Follow the commands below | 14 managed titles, 16 packages including two practice versions, SheepPkg and its Sheep Update launcher |
| Two clean builds | `make regression` from a clean commit | Default CueSheet, suite, setup, comparisons and corruption checks. Run the SDK and managed paths separately |

For a managed build, use a checkout of the Classic SDK containing the
[locked revision](../tools/classic-sdk.lock). The build extracts that commit
and applies the tracked patch privately. The checkout can live anywhere.
Point SHEEP_PREVIEWS at the materialized previews directory specified in
[the update guide](updates.md). An empty build directory and explicit SDK
prevent accidental reuse of an old PressView binary.

```sh
export CLASSIC_SDK=/path/to/classic-sdk
export SHEEP_PREVIEWS=/path/to/SheepStation-Assets/previews
git -C "$CLASSIC_SDK" cat-file -e "$(cat tools/classic-sdk.lock)^{commit}"
make doctor
make test
make update-disc
python3 -B tests/update_feed.py
shasum -a 256 "build/update-trial/Sheep Updates.dsk" build/update-trial/updates/catalog.json
```

Record the image digest and the catalog digest separately. The catalog hash
in a delivery filename identifies the catalog. It cannot verify the disc.
Use the same pinned checkout for the [icon check](artwork.md#reproduce-the-local-lfs-trial) and previews. The basic
build uses checked-in Rez resources and generated audio.

## 3. Change one thing and prove it

Use the [QEMU acceptance run](qemu.md) for a second emulator check of local features and optional host fallbacks.


1. Write down the user action, expected result and the failure to reproduce.
   Use [the migration checklist](regression.md#application-migration) and
   [development guide](development.md) for new apps. Prefer a shared fix only
   when a second caller demonstrates the same need.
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

[Apps #1](https://github.com/khawkins98/SheepStation-Apps/issues/1) tracks
the first standalone candidate. [SheepStation #111](https://github.com/khawkins98/SheepStation/issues/111)
tracks distribution and integration. A source PR need not close either.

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
