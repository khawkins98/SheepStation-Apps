"""Bundle the built guest tools for SheepStation's Guest Tools disc.

`make guest-tools` runs this, which compiles them first. The bundle layout and hash rules are in
docs/guest-tools.md; tools/guest_tools_verify.py checks the result.
"""
import binascii
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile

from guest_contract import HEADERS, check_record
from guest_tools_verify import SCHEMA, content_sha256, forks, sha, verify

ROOT = Path(__file__).resolve().parents[1]
REPOSITORY = "https://github.com/khawkins98/SheepStation-Apps"
# Raise this when the set of programs or the meaning of the bundle changes.
VERSION = 3
# artifact id: (program, source stem, MacBinary date in seconds since 1904).
# Retro68 stamps the build time. SheepStation's disc has carried these fixed
# v1.0.0-rc.2 dates since, and its installer compares whole files, so they must
# match RC2_BUILD_EPOCHS in SheepStation's make-guest-tools-disc.py.
PROGRAMS = {
    "guest-system-report": ("GuestSystemReport", "guest_system_report", 3880448111),
    "network-check": ("NetworkCheck", "network_check", 3880448107),
    "set-time-zone": ("SetTimeZone", "set_time_zone", 3880448106),
    "shared-folder-helper": ("SharedFolderHelper", "shared_folder_helper", 3880448109),
    "open-start-page": ("OpenStartPage", "open_start_page", 3880448115),
    "system-preset": ("SystemPreset", "system_preset", 3880448120),
    "desktop-setup": ("DesktopSetup", "desktop_setup", 3880448122),
    "sheepstation-dock": ("SheepStationDock", "sheepstation_dock", 3880448150),
}
# Libraries whose licence notices NOTICE.txt carries, and where they come from.
TOOLCHAIN = "/Retro68-build/toolchain/"
NOTICED = {"libretrocrt.a", "libgcc.a", "libc.a", "libInterfaceLib.a", "libAppearanceLib.a",
           "libObjectSupportLib.a"}


def normalized(data, epoch):
    """Replace the two build dates and the header CRC that covers them."""
    header = bytearray(data[:128])
    header[91:99] = epoch.to_bytes(4, "big") * 2
    header[124:126] = binascii.crc_hqx(header[:124], 0).to_bytes(2, "big")
    return bytes(header) + data[128:]


def check_notice(notice, toolchain, build):
    """A new compiler or library needs a licence review, not a stale notice."""
    if f"revision {toolchain.split(':')[1]}\n" not in notice:
        raise ValueError("NOTICE.txt names another toolchain. Review its licences, then update it.")
    for program, stem, _ in PROGRAMS.values():
        own = {f"CMakeFiles/{program}.dir/{stem}.c.obj", "linker stubs"}
        loaded = set(re.findall(r"^LOAD (.+)$", (build / f"{program}.map").read_text(), re.M))
        if not own <= loaded:
            raise ValueError(f"{program}.map does not list the program's own object")
        # Everything else must be a reviewed library from the pinned toolchain.
        unknown = sorted(path for path in loaded - own
                         if not path.startswith(TOOLCHAIN) or Path(path).name not in NOTICED)
        if unknown:
            raise ValueError(f"NOTICE.txt does not cover {', '.join(unknown)}")


def source_state():
    """Return the commit and uncommitted changes of exactly this checkout."""
    # Ignore GIT_DIR and similar settings, which could describe another tree.
    env = {key: value for key, value in os.environ.items() if not key.startswith("GIT_")}

    def git(*args):
        return subprocess.check_output(["git", *args], cwd=ROOT, env=env, text=True).strip()

    if Path(git("rev-parse", "--show-toplevel")).resolve() != ROOT.resolve():
        raise ValueError(f"{ROOT} is not the top of a Git checkout")
    return git("rev-parse", "HEAD"), git("status", "--porcelain", "--untracked-files=all")


def check_replaceable(out):
    """Never delete anything but an earlier bundle, which may be damaged or older."""
    if not os.path.lexists(out):
        return
    if out.is_symlink() or not out.is_dir():
        raise ValueError(f"{out} is not a folder. Move it away first.")
    names = {path.relative_to(out).as_posix() for path in out.rglob("*")}
    if not names:
        return
    try:
        old = json.loads((out / "bundle.json").read_bytes())
        known = old["schema"] == SCHEMA
    except (OSError, ValueError, KeyError, TypeError, RecursionError):
        old, known = {}, False
    # Exact names only: those written today, and those an earlier version listed.
    ours = {"bundle.json", "NOTICE.txt", "icons"}
    for program, stem, _ in PROGRAMS.values():
        ours |= {f"{program}.bin", f"icons/{stem}_icon.r"}
    if known:
        files, artifacts = old.get("files"), old.get("artifacts")
        ours |= set(files) if isinstance(files, dict) else set()
        for row in artifacts.values() if isinstance(artifacts, dict) else ():
            if isinstance(row, dict) and isinstance(row.get("file"), str):
                ours.add(row["file"])
    other = sorted(names - ours)
    if not known or other:
        raise ValueError(f"{out} is not an earlier bundle"
                         + (f" (found {', '.join(other)})" if other else "") + ". Move it away first.")


def bundle(build, out, source):
    """Write the bundle for programs compiled while the checkout was in state `source`."""
    check_replaceable(out)
    toolchain = (ROOT / "tools/retro68.lock").read_text().strip()
    shared = ROOT / "kit/GuestTools"
    record = (shared / "shared-headers.json").read_bytes()
    check_record(record, {name: (shared / name).read_bytes() for name in HEADERS})
    headers = {key: json.loads(record)[key] for key in ("version", "files")}
    notice = (ROOT / "guest-tools/NOTICE.txt").read_bytes()
    check_notice(notice.decode("ascii"), toolchain, build)
    out.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=out.parent, prefix=".guest-tools-") as temp:
        stage = Path(temp) / "bundle"
        (stage / "icons").mkdir(parents=True)
        artifacts, files = {}, {"NOTICE.txt": sha(notice)}
        (stage / "NOTICE.txt").write_bytes(notice)
        for key, (program, stem, epoch) in PROGRAMS.items():
            data = normalized((build / f"{program}.bin").read_bytes(), epoch)
            data_fork, resource_fork = forks(data, program, "APPL", "NSGT")
            (stage / f"{program}.bin").write_bytes(data)
            artifacts[key] = dict(file=f"{program}.bin", type="APPL", creator="NSGT",
                                  data_sha256=sha(data_fork), resource_sha256=sha(resource_fork),
                                  file_sha256=sha(data))
            icon = f"icons/{stem}_icon.r"
            shutil.copyfile(ROOT / "guest-tools" / icon, stage / icon)
            files[icon] = sha((stage / icon).read_bytes())
        manifest = dict(schema=SCHEMA, version=VERSION, toolchain=toolchain,
                        shared_headers=headers, artifacts=artifacts, files=files)
        manifest["content_sha256"] = content_sha256(manifest)
        manifest["provenance"] = dict(repository=REPOSITORY, commit=source[0], dirty=bool(source[1]))
        (stage / "bundle.json").write_text(json.dumps(manifest, indent=2, sort_keys=True) + "\n")
        verify(stage)
        if source_state() != source:
            raise ValueError("The checkout changed during the build. Run it again.")
        if out.exists():
            os.replace(out, Path(temp) / "previous")
        os.replace(stage, out)
    return manifest


def main():
    # Both folders are fixed: a setting that moved them could delete or describe something else.
    build, out = ROOT / "build/guest-tools", ROOT / "out/guest-tools"
    try:
        check_replaceable(out)
        source = source_state()
        # Start clean, so no earlier object or icon can reach the bundle.
        if build.exists():
            shutil.rmtree(build)
        subprocess.run(["make", "--no-print-directory", "guest-tools-compile"], cwd=ROOT, check=True)
        manifest = bundle(build, out, source)
    except (OSError, ValueError, subprocess.CalledProcessError) as error:
        raise SystemExit(f"No guest tools bundle written: {error}")
    if manifest["provenance"]["dirty"]:
        print("WARNING: uncommitted changes. This bundle cannot be traced to its commit.")
    print(f"Bundled {out}")


if __name__ == "__main__":
    main()
