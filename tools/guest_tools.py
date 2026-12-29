"""Bundle the built guest tools for SheepStation's Guest Tools disc.

`make guest-tools` compiles them first. The bundle layout and hash rules are in
docs/guest-tools.md; tools/guest_tools_verify.py checks the result.
"""
import argparse
import binascii
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile

from guest_tools_verify import SCHEMA, content_sha256, forks, sha, verify

ROOT = Path(__file__).resolve().parents[1]
REPOSITORY = "https://github.com/khawkins98/SheepStation-Apps"
# Raise this when the set of programs or the meaning of the bundle changes.
VERSION = 1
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
# Libraries whose licence notices NOTICE.txt carries.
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
    for program, _, _ in PROGRAMS.values():
        linked = set(re.findall(r"^LOAD .*/(lib\w+\.a)$", (build / f"{program}.map").read_text(), re.M))
        if not linked:
            raise ValueError(f"No linked libraries listed in {program}.map")
        if linked - NOTICED:
            raise ValueError(f"NOTICE.txt does not cover {', '.join(sorted(linked - NOTICED))}")


def git(*args):
    return subprocess.check_output(["git", *args], cwd=ROOT, text=True).strip()


def bundle(build, out):
    toolchain = (ROOT / "tools/retro68.lock").read_text().strip()
    headers = json.loads((ROOT / "kit/GuestTools/shared-headers.json").read_text())
    notice = (ROOT / "guest-tools/NOTICE.txt").read_bytes()
    check_notice(notice.decode("ascii"), toolchain, build)
    out.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=out.parent, prefix=".guest-tools-") as temp:
        stage = Path(temp) / "bundle"
        (stage / "icons").mkdir(parents=True)
        artifacts, files = {}, {"NOTICE.txt": sha(notice)}
        (stage / "NOTICE.txt").write_bytes(notice)
        for key, (program, source, epoch) in PROGRAMS.items():
            data = normalized((build / f"{program}.bin").read_bytes(), epoch)
            data_fork, resource_fork = forks(data, program, "APPL", "NSGT")
            (stage / f"{program}.bin").write_bytes(data)
            artifacts[key] = dict(file=f"{program}.bin", type="APPL", creator="NSGT",
                                  data_sha256=sha(data_fork), resource_sha256=sha(resource_fork),
                                  file_sha256=sha(data))
            icon = f"icons/{source}_icon.r"
            shutil.copyfile(ROOT / "guest-tools" / icon, stage / icon)
            files[icon] = sha((stage / icon).read_bytes())
        manifest = dict(schema=SCHEMA, version=VERSION, toolchain=toolchain,
                        shared_headers=headers["version"], artifacts=artifacts, files=files)
        manifest["content_sha256"] = content_sha256(manifest)
        manifest["provenance"] = dict(repository=REPOSITORY, commit=git("rev-parse", "HEAD"),
                                      dirty=bool(git("status", "--porcelain")))
        (stage / "bundle.json").write_text(json.dumps(manifest, indent=2, sort_keys=True) + "\n")
        verify(stage)
        if out.exists():
            os.replace(out, Path(temp) / "previous")
        os.replace(stage, out)
    return manifest


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("build", type=Path)
    parser.add_argument("out", type=Path)
    args = parser.parse_args()
    manifest = bundle(args.build.resolve(), args.out.resolve())
    if manifest["provenance"]["dirty"]:
        print("WARNING: uncommitted changes. This bundle cannot be traced to its commit.")
    print(f"Bundled {args.out} content_sha256 {manifest['content_sha256']}")


if __name__ == "__main__":
    main()
