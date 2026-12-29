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


def make(target, **paths):
    settings = [f"GUEST_TOOLS_{key.upper()}={path}" for key, path in paths.items()]
    subprocess.run(["make", target, *settings], cwd=ROOT, check=True)


def fork_hashes(build):
    return {program: tuple(sha(fork) for fork in
                           forks((build / f"{program}.bin").read_bytes(), program, "APPL", "NSGT"))
            for program, _, _ in PROGRAMS.values()}


def main():
    (ROOT / "build").mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=ROOT / "build", prefix="guest-tools-test-") as temp:
        temp = Path(temp)
        bundles = []
        for name in ("first", "second"):
            make("guest-tools", build=temp / name, out=temp / f"{name}-out")
            bundles.append(verify(temp / f"{name}-out"))
        if bundles[0]["content_sha256"] != bundles[1]["content_sha256"]:
            raise SystemExit("Two clean builds produced different bundles")
        raw = [(temp / name / f"{program}.bin").read_bytes()[91:99]
               for name in ("first", "second") for program, _, _ in PROGRAMS.values()]
        if len(set(raw)) < 2:
            raise SystemExit("The builds share one time stamp, so the date rule was not tested")
        original = fork_hashes(temp / "first")

        # Edit only the icons, rebuild in place, then put them back.
        source, build = temp / "source", temp / "incremental"
        shutil.copytree(ROOT / "guest-tools", source / "guest-tools")
        shutil.copytree(ROOT / "kit/GuestTools", source / "kit/GuestTools")
        make("guest-tools-compile", src=source, build=build)
        if fork_hashes(build) != original:
            raise SystemExit("The incremental tree does not start from the clean build")
        icons = {path: path.read_text() for path in (source / "guest-tools/icons").glob("*.r")}
        for path, text in icons.items():
            digit = re.search(r'\$"([0-9A-F])', text)
            path.write_text(text[:digit.start(1)] + ("F" if digit[1] != "F" else "0") + text[digit.end(1):])
        make("guest-tools-compile", src=source, build=build)
        edited = fork_hashes(build)
        for program, (data, resource) in edited.items():
            if data != original[program][0] or resource == original[program][1]:
                raise SystemExit(f"{program}: an icon edit must change the resource fork alone")
        make("guest-tools-compile", src=source, build=temp / "clean")
        if fork_hashes(temp / "clean") != edited:
            raise SystemExit("An incremental icon edit differs from a clean build")
        for path, text in icons.items():
            path.write_text(text)
        make("guest-tools-compile", src=source, build=build)
        if fork_hashes(build) != original:
            raise SystemExit("Reverting the icons did not restore the original programs")
    print(f"Guest tools build checks passed, content_sha256 {bundles[0]['content_sha256']}")
    for key, entry in sorted(bundles[0]["artifacts"].items()):
        print(f"- {key}: data {entry['data_sha256']} resource {entry['resource_sha256']}")


if __name__ == "__main__":
    main()
