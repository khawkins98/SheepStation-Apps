# Contributing to SheepStation Apps

Read the [development guide](docs/start-here.md) for the pinned toolchain and
test paths. Start a feature branch from current `origin/main`. Run `make test`
and the build and guest checks relevant to the change. Keep disk images,
proprietary software, builds and screenshots outside Git.

## Commit messages and pull requests

* Use plain ASCII for commit messages. Limit commit subjects and PR titles to
  72 ASCII characters. Explain the reason for the change in the body.
* Credit human contributors only. Omit AI co-author trailers, assistant
  session links and generated footers from commits, PRs, issues and comments.
* State what changed, how you tested it and what remains unmeasured. Use
  a standalone line such as `Fixes #123` only when intentionally closing an issue.
  Review the final squash title and body before merging.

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
