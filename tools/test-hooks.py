"""Exercise the hook in a disposable clone, never against the caller's index."""

import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

root = Path(__file__).resolve().parents[1]
env = {k: v for k, v in os.environ.items() if not k.startswith("GIT_")}
env.update(GIT_CONFIG_NOSYSTEM="1", GIT_CONFIG_GLOBAL=os.devnull)


def run(*args, reject=None):
    cmd = subprocess.run(args, cwd=repo, env=env, capture_output=True, text=True)
    if reject is None:
        cmd.check_returncode()
    elif not cmd.returncode or reject not in cmd.stderr:
        raise RuntimeError(f"Expected {reject!r} from {args}: {cmd.stderr}")


with tempfile.TemporaryDirectory() as tmp:
    repo = Path(tmp)
    run("git", "init", "-q")
    run("git", "config", "user.name", "Test")
    run("git", "config", "user.email", "test@example.org")
    lfs = "--lfs" in sys.argv
    hooks = repo / ".git/hooks"
    if lfs:
        run("git", "lfs", "install", "--local")
        original = {name: (hooks / name).read_bytes() for name in
                    ("pre-push", "post-commit", "post-checkout", "post-merge")}
    shutil.copytree(root / ".githooks", repo / ".githooks")
    (repo / "tools").mkdir()
    shutil.copy(root / "tools/install-hooks.py", repo / "tools")
    install = (sys.executable, "tools/install-hooks.py")
    run("git", "config", "core.hooksPath", "custom")
    run(*install, reject="Custom hook path")
    run("git", "config", "--unset", "core.hooksPath")
    target = hooks / "commit-msg"
    target.write_text("custom")
    run(*install, reject="Refusing to overwrite")
    if target.read_text() != "custom":
        raise RuntimeError("Replaced custom hook")
    target.unlink()
    run(*install)
    run(*install)
    title = (sys.executable, ".githooks/commit-msg", "--title")
    for value in ("feat(guest-tools): review setup", "docs: explain setup",
                  "perf(jit,ati): reduce work", "fix: " + "x" * 67):
        run(*title, value)
    for value in ("Unscoped prose", "fix(): no scope", "bad: unknown", "fix(scope): ",
                  "docs:  leading space", "fix: trailing space ", "docs: #1\nfix: extra"):
        run(*title, value, reject="commit-msg")
    run(*title, "fix: " + "x" * 68, reject="72")
    run(*title, "feat: caf\u00e9", reject="ASCII")
    run(*title, "docs: does not close #1", reject="closure")
    run(*title, "docs: Generated with [Claude Code]", reject="session")
    commit = ("git", "commit", "--allow-empty", "-m")
    run(*commit, "fix: handle missing files\n\nFixes #12\nPart of #9")
    for phrase in ("does not fix #1", "resolves GH-3 later and fixes #4",
                   "close\nowner/repo#42", "```\nCloses #1\n```", "  Fixes #2",
                   "See: fixed https://github.com/example/repo/issues/1"):
        run(*commit, "test: protect references\n\n" + phrase, reject="closure")
    run(*commit, "x" * 72 + "\n\nCo-authored-by: Claude Shannon <test@example.org>")
    run(*commit, 'Test\n\nCo-authored-by: "Claude Shannon" <test@example.org>\nReviewed-by: Gemini')
    for name in ("Claude", "AI Assistant", "Copilot", "ChatGPT", "GPT-5", "Codex",
                 "Gemini", "Cursor", "Claude Opus 4.5", "OpenAI Codex", "Gemini CLI",
                 "Gemini Code Assist", "Codex CLI", "GitHub Copilot Chat", "Cursor AI",
                 "Claude Code [bot]", "Claude Code (model)", "Claude Code[bot]",
                 '"Claude Code"', "Anthropic Claude", "OpenAI o3"):
        run(*commit, f"Test\n\n  CO-authored-by: {name} <bot@example.org>", reject="human")
    run(*commit, "Test\n\nCo-Authored-By: ChatGPT", reject="human")
    run(*commit, "Test\n\nCo-Authored-By: Alias <noreply@anthropic.com>", reject="human")
    for line in ("Claude-Session: private", "https://claude.ai/code/session",
                 "Generated with [Claude Code](link)"):
        run(*commit, "Test\n\n" + line, reject="session")
    run(*commit, "x" * 73, reject="72")
    run(*commit, "Test\n\n\u2603", reject="ASCII")
    # Git supplies a preview of staged changes to the editor in verbose mode.
    (repo / "fixture").write_text("caf\u00e9\n", encoding="utf-8")
    run("git", "add", "fixture")
    editor = repo / "editor"
    editor.write_text('#!/bin/sh\n{ echo Subject; cat "$1"; } > draft && mv draft "$1"\n')
    editor.chmod(0o755)
    env["GIT_EDITOR"] = "./editor"
    run("git", "commit", "-v")
    fixture = repo / "fixture"
    fixture.write_text("caf\u00e9\nCo-authored-by: Codex <test@example.org>\n", encoding="utf-8")
    run("git", "add", "fixture")
    fixture.write_text("caf\u00e9\nunstaged \u2603\n", encoding="utf-8")
    run("git", "commit", "-vv")
    if fixture.read_text(encoding="utf-8") != "caf\u00e9\nunstaged \u2603\n":
        raise RuntimeError("Verbose commit changed the unstaged file")
    fake = ("Subject\n\n# ------------------------ >8 ------------------------\n"
            "# Do not modify or remove the line above.\n# Everything below it will be ignored.\n"
            "diff --git a/fixture b/fixture\nCo-Authored-By: Codex <test@example.org>")
    run(*commit, fake, reject="human")
    run("git", "commit", "--allow-empty", "-e", "-m", fake, reject="human")
    (repo / "message").write_text(fake)
    run("git", "commit", "--allow-empty", "-F", "message", reject="human")
    if lfs:
        for name, data in original.items():
            hook = hooks / name
            if hook.read_bytes() != data or not os.access(hook, os.X_OK):
                raise RuntimeError(f"Changed LFS hook {name}")
        run("git", "lfs", "track", "*.bin")
        (repo / "test.bin").write_bytes(b"fixture")
        run("git", "add", ".gitattributes", "test.bin")
        run(*commit, "Track a fixture")
        run("git", "lfs", "fsck")
print("Commit guard OK" + (" with Git LFS" if lfs else ""))
