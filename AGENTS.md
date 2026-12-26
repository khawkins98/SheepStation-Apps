# Working in SheepStation-Apps

- Start with [source and build selection](docs/start-here.md) and
  [contribution rules](CONTRIBUTING.md). Check the remote, branch, status
  and worktrees. Start new work from fetched `origin/main` in your own
  checkout. Preserve other people's edits and active worktrees.
- For a first app, follow [SheepCount](docs/first-app.md). For an existing
  app, read [development conventions](docs/development.md) and its entry
  in [the family guide](docs/family.md#first-use). Keep changes local until two
  callers need a shared API.
- For a UI change, read the [Mac OS 9 design principles](docs/mac-os-9-design.md)
  and [SheepStation design system](docs/application-design.md). Use the
  [classic Mac design and theme checks](docs/classic-practice.md#design-the-window-before-drawing-it)
  before laying out controls and again when reviewing the working app.
  Check that people can [finish the primary task with every palette
  closed](docs/regression.md#compact-desktop-checks).
- For recordable commands, Apple Event replies or host doubles, start
  with [the recording exercise](docs/recordable-first.md).
- Run `make test`, the affected build and its [verification and guest
  checks](docs/regression.md). Report exact revisions, commands, digests,
  observations and unmeasured steps. Without guest media, finish host checks
  and leave a [guest handoff](docs/start-here.md#4-leave-the-next-person-a-record).
- Use only an owned disposable guest, a private writable disk and trusted
  read-only media. Never mount guest disks on the host or share a writable
  image. Keep media, captures, binaries, proprietary tools and lab paths
  out of Git.
- Use the [PR template](.github/pull_request_template.md). Keep one outcome
  per PR. No assistant credits or session links. Leave merge, distribution
  and media uploads for explicit maintainer approval.
