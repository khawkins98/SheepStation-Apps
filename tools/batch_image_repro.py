"""Rebuild SheepBatchImage from scratch and compare both forks with the recorded hashes.

The two halves are separate commands because GitHub's Mac runners cannot run
the Retro68 container:

  rust   compile the Rust archive on the declared host platform (macOS arm64)
  link   link that archive with the pinned Retro68 image, then compare

Run both in order on a Mac with Docker to repeat the whole check locally.
"""
from __future__ import annotations

import json
from pathlib import Path
import shutil
import sys

import rust_ppc
from verify import inspect_app

ROOT = rust_ppc.ROOT
EXPECTED = ROOT / "tools" / "batch-image.expected.json"
PRESET = rust_ppc.PRESETS["batch-image-rust"]
BUILD = ROOT / PRESET.build_rel
ARCHIVE = BUILD / "rust-half.a"


def build_rust() -> int:
    # Delete the last build before anything can refuse to run. Otherwise `link`
    # would find the old archive and report a match for source nobody compiled.
    shutil.rmtree(BUILD, ignore_errors=True)
    lock = rust_ppc.load_lock()
    target = rust_ppc.verify_target_spec(ROOT, lock)
    rust = rust_ppc.verify_rust_toolchain(ROOT, lock)
    # Cargo puts the host triple into the compiler_builtins crate ID, and that ID
    # is part of the function names stored in the executable. Another host gives
    # the same machine code under a different hash, so refuse it here instead of
    # reporting a confusing mismatch later.
    if rust["host"] != lock["declared_host_triple"]:
        print(f"Run this half on {lock['declared_host_triple']}, not {rust['host']}", file=sys.stderr)
        return 1
    built = rust_ppc.build_rust_staticlib(ROOT, lock, rust, target, BUILD, preset=PRESET)
    shutil.copyfile(built["raw_archive"], ARCHIVE)
    print(f"Rust archive on {rust['host']}: sha256={built['raw_archive_sha256']}")
    return 0


def link_and_compare() -> int:
    if not ARCHIVE.is_file():
        print(f"Missing {ARCHIVE.relative_to(ROOT)}. Run the rust half first.", file=sys.stderr)
        return 1
    # Recompile the C half too. An incremental build could hide a stale object.
    shutil.rmtree(BUILD / "cmake", ignore_errors=True)
    expected = json.loads(EXPECTED.read_text(encoding="utf-8"))
    retro = rust_ppc.verify_retro68_toolchain(ROOT, rust_ppc.load_lock())
    linked = rust_ppc.repack_and_link_retro68(ROOT, retro, ARCHIVE, BUILD, preset=PRESET)
    app = PRESET.apps[0]
    forks = inspect_app(linked["macbinary_path"].read_bytes(), app.name, app.creator)
    if forks["data"] != linked["pef_sha256"]:
        print("The packaged data fork is not the linked executable", file=sys.stderr)
        return 1
    failed = False
    for key, actual in (("pef_sha256", linked["pef_sha256"]), ("resource_sha256", forks["resource"])):
        same = actual == expected[key]
        failed |= not same
        print(f"{'MATCH' if same else 'DIFFERENT'} {key}\n  expected {expected[key]}\n  rebuilt  {actual}")
    if failed:
        print(
            f"The rebuilt application differs from {EXPECTED.relative_to(ROOT)}.\n"
            "The recorded hashes identify the build that passed the guest checks. If you\n"
            "meant to change the application, repeat those checks before recording new hashes.",
            file=sys.stderr,
        )
    return int(failed)


if __name__ == "__main__":
    commands = {"rust": build_rust, "link": link_and_compare}
    if len(sys.argv) != 2 or sys.argv[1] not in commands:
        raise SystemExit("usage: python3 -B tools/batch_image_repro.py {rust|link}")
    raise SystemExit(commands[sys.argv[1]]())
