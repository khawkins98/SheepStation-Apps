#!/usr/bin/env python3
"""Boot a private Mac OS 9.2.2 clone in SheepStation and run one probe.

Reuses SheepStation's run_isa_conformance.py for the disk clone, exchange
volume, launch, nonce check and shutdown, and replaces only the application
and journal names. Needs a built SheepStation checkout and its e2e Python
environment. The system disk is cloned, never opened for writing.
"""
import argparse
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

APP = "ContainedModule"
JOURNAL = "contained.txt"
REQUIRED = ("recurse-runaway", "stop-request", "events-during-loop", "two-at-once", "service-stop",
            "service-missing", "document-survives", "guard-control", "mixed-cycles")


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("sheepstation", type=Path)
    ap.add_argument("app", type=Path, help="ContainedChecked.bin or ContainedStock.bin")
    ap.add_argument("out", type=Path)
    ap.add_argument("--system", type=Path, required=True, help="installed 9.2.2 disk image")
    args = ap.parse_args()
    sys.path.insert(0, str(args.sheepstation.resolve() / "SheepShaver" / "e2e"))
    import run_isa_conformance as isa

    def with_hfs(disk_args, home, *copies):
        env = {"PATH": "/opt/homebrew/bin:/usr/local/bin:/usr/bin:/bin", "HOME": str(home)}
        home.mkdir(exist_ok=True)
        subprocess.run(["hmount", *disk_args], env=env, check=True, capture_output=True)
        try:
            for copy in copies:
                subprocess.run(["hcopy", *copy], env=env, check=True, capture_output=True)
        finally:
            subprocess.run(["humount"], env=env, capture_output=True)

    def build_disk(work, app_bin):
        bare, wrapped = work / "testout.hfs", work / "testout.dsk"
        with bare.open("wb") as volume:
            volume.truncate(64 * 1024 * 1024)
        subprocess.run(["hformat", "-f", "-l", "TestOut", str(bare)], check=True, capture_output=True)
        with bare.open("r+b") as volume:
            volume.write(b"LK")
        with_hfs([str(bare)], work / "hfs-home", ["-m", str(app_bin), f":{APP}"])
        subprocess.run([str(isa.SHEEP), "media", "wrap", str(bare), "--output", str(wrapped),
                        "--writable"], check=True, capture_output=True)
        return wrapped

    def read_journal(disk, work):
        with_hfs([str(disk), "1"], work / "hfs-read", ["-r", f":{JOURNAL}", str(work / JOURNAL)])
        return (work / JOURNAL).read_text(errors="replace").replace("\r", "\n")

    def launch(driver):
        from sse2e import finder
        first = driver.snapshot(timeout=10.0)
        if finder.is_control_strip_owner(first) or not finder.is_finder_owner(first):
            driver.click(80, 80, settle=0.5)
        driver.wait_for(lambda s: finder.is_finder_owner(s) and not finder.is_control_strip_owner(s)
                        and finder.effective_front_window(s) is not None,
                        step="finder_ready_before_launch", timeout=30.0)
        finder.open_app(driver, APP, folder_path=("TestOut",), window_title=APP, timeout=60.0)

    isa.build_testout_disk, isa.read_testout_journal, isa._launch_probe = build_disk, read_journal, launch
    isa.REQUIRED_CAPSULES = REQUIRED
    args.out.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="contained-", dir=args.out) as scratch:
        tempfile.tempdir = scratch
        result = args.out / "result.json"
        code = isa.run_single_boot_pass(argparse.Namespace(
            system=args.system, profile=isa.PROFILE, app_bin=args.app.resolve(), native_nvram="off",
            pass_name="contained", interp_range=None, use_jit=None, result_json=result))
        for log in Path(scratch).glob("*/*"):
            if log.name in ("boot.log", "wrapper.log", JOURNAL):
                shutil.copy(log, args.out / log.name)
        tempfile.tempdir = None
    if result.is_file():
        report = json.loads(result.read_text())
        print(report["journal"])
        print("BOOT", report["boot_verdict"])
    print("RUN", "passed" if code == 0 else f"exit={code}")
    return code


if __name__ == "__main__":
    raise SystemExit(main())
