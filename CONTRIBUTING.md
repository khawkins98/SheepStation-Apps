# Contributing to SheepStation Apps

1. [Check your checkout](docs/start-here.md#1-identify-the-source) and start
   a feature branch from freshly fetched `origin/main`. [Choose a build](docs/start-here.md#2-choose-one-delivery-path).
   New to SheepKit? [Build a small utility](docs/first-app.md) first.
2. Follow [development conventions](docs/development.md). For UI changes,
   use the [Mac OS 9 principles](docs/mac-os-9-design.md) and
   [design system](docs/application-design.md) to choose and review controls.
3. Run `make test`, the affected build and the relevant
   [guest checks](docs/regression.md#guest-checks). [Record the results](docs/start-here.md#4-leave-the-next-person-a-record).
   Keep disk images, proprietary software, builds and screenshots outside Git.

When a task changes, update the instructions where readers do it. Put first
actions and limits in the [family guide](docs/family.md#first-use), build
choices in the [developer guide](docs/start-here.md#2-choose-one-delivery-path)
and acceptance checks in the [regression guide](docs/regression.md).
Change the [README](README.md) when the way in changes. Keep earlier
candidate results tied to the builds tested. See the [agent checklist](AGENTS.md)
for handoffs.

## Commits, pull requests and squash merges

Follow [SheepStation's conventions](https://github.com/khawkins98/SheepStation/blob/main/CONTRIBUTING.md#branches-commits-and-pull-requests).
Give each PR one coherent outcome. Write the title as the commit subject you
want on `main`. Use `type(scope): subject` or `type: subject` with a short
imperative description and at most 72 printable ASCII characters in total.

Use `feat`, `fix`, `perf`, `docs`, `diag`, `test`, `bench`, `refactor` or
`chore`. A scope names the affected component. For example, `docs: explain
the review process` needs no scope. Run the same title check as CI locally.

```sh
python3 .githooks/commit-msg --title "feat(packages): show package details below the list"
```

Use the same style for local commits. The local hook checks ASCII across
the message and caps subjects at 72 characters. The PR check also enforces
the conventional prefix. Keep AI credits, generated footers and assistant
session links out of commits, PRs, issues and comments. Credit human
contributors only.

Use the [PR template](.github/pull_request_template.md). Describe the user
impact, implementation, acceptance evidence, checks on the final revision
and remaining limits. Put each intentional issue closure on a separate line
starting in column one, such as `Fixes #123`. For partial work, use
`Part of #123`. Avoid closing keywords in titles, examples and negations.

When squash merging, use the reviewed PR title even for a single-commit
PR. Check the final subject length including any appended PR number. Edit
the proposed body to remove intermediate commit messages and check credits,
links and issue references before confirming the merge.

## Enable the local commit check

Review [the hook](.githooks/commit-msg), then run these commands from the
repository root with Python 3 available on your PATH.

```sh
python3 tools/test-hooks.py
python3 tools/install-hooks.py
```

The installer copies only `commit-msg` to Git's hooks directory. It applies
across linked worktrees in this clone and leaves other hooks in place.
It refuses a custom `core.hooksPath` or a different existing hook. If you have
a custom setup, call this hook from your own commit-msg handler, passing
the message path and propagating any failure.

Rerun the installer after pulling hook changes. If it reports a different
copy, compare the reported file with `.githooks/commit-msg`, move the old
copy aside after review, then run the installer again. A new clone needs
its own installation.

The hook checks ASCII, subject length and common assistant names, accounts
and footers. Local hooks cannot identify every alias, enforce PR text or
check a squash commit created on GitHub. Review these manually.

For editor commits with `git commit -v` or `-vv`, the hook recognizes Git's
default `#` comment and scissors format. It skips standard patch lines but
still checks unprefixed trailers below the marker. Custom comment characters
and diff prefixes are unsupported. If a preview is pasted into a message,
review the final text for lines that look like patch content.
