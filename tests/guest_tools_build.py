"""Build the guest tools with the pinned compiler: repeatable, and never with a stale icon."""
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
from guest_tools import PROGRAMS
from guest_tools_verify import forks, sha, verify


def checkout(path):
    """Copy the working sources into their own repository, which the bundler requires."""
    path.mkdir()
    for name in ("Makefile", ".gitignore"):
        shutil.copy(ROOT / name, path)
    for name in ("tools", "guest-tools", "kit/GuestTools"):
        shutil.copytree(ROOT / name, path / name, ignore=shutil.ignore_patterns("__pycache__"))
    for command in (["init", "-q"], ["add", "."],
                    ["-c", "user.name=t", "-c", "user.email=t@example.invalid",
                     "-c", "core.hooksPath=/dev/null", "commit", "-qm", "test: fixture"]):
        subprocess.run(["git", *command], cwd=path, check=True)
    return path


def make(target, tree):
    subprocess.run(["make", target], cwd=tree, check=True)


def fork_hashes(tree):
    return {program: tuple(sha(fork) for fork in forks(
                (tree / f"build/guest-tools/{program}.bin").read_bytes(), program, "APPL", "NSGT"))
            for program, _, _ in PROGRAMS.values()}


def main():
    (ROOT / "build").mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=ROOT / "build", prefix="guest-tools-test-") as temp:
        trees = [checkout(Path(temp) / name) for name in ("first", "second")]
        for tree in trees:
            make("guest-tools", tree)
        first, second = (verify(tree / "out/guest-tools") for tree in trees)
        if first["content_sha256"] != second["content_sha256"]:
            raise SystemExit("Two clean builds produced different bundles")
        dates = {(tree / f"build/guest-tools/{program}.bin").read_bytes()[91:99]
                 for tree in trees for program, _, _ in PROGRAMS.values()}
        if len(dates) < 2:
            raise SystemExit("The builds share one time stamp, so the date rule was not tested")
        original = fork_hashes(trees[0])

        # Edit only the icons, rebuild in place, then put them back.
        tree = trees[0]
        icons = {path: path.read_text() for path in (tree / "guest-tools/icons").glob("*.r")}
        for path, text in icons.items():
            digit = re.search(r'\$"([0-9A-F])', text)
            path.write_text(text[:digit.start(1)] + ("F" if digit[1] != "F" else "0") + text[digit.end(1):])
        make("guest-tools-compile", tree)
        edited = fork_hashes(tree)
        for program, (data, resource) in edited.items():
            if data != original[program][0] or resource == original[program][1]:
                raise SystemExit(f"{program}: an icon edit must change the resource fork alone")
        for path in icons:
            shutil.copy(path, trees[1] / path.relative_to(tree))
        shutil.rmtree(trees[1] / "build/guest-tools")
        make("guest-tools-compile", trees[1])
        if fork_hashes(trees[1]) != edited:
            raise SystemExit("An incremental icon edit differs from a clean build")
        for path, text in icons.items():
            path.write_text(text)
        make("guest-tools-compile", tree)
        if fork_hashes(tree) != original:
            raise SystemExit("Reverting the icons did not restore the original programs")
    print(f"Guest tools build checks passed, content_sha256 {first['content_sha256']}")
    for key, entry in sorted(first["artifacts"].items()):
        print(f"- {key}: data {entry['data_sha256']} resource {entry['resource_sha256']}")


if __name__ == "__main__":
    main()
