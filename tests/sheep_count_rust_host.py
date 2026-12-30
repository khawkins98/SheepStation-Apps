"""Run Rust unit tests and host C-vs-Rust differential checks for SheepCountRust."""
from __future__ import annotations

import os
from pathlib import Path
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import rust_ppc


def main() -> int:
    lock = rust_ppc.load_lock(rust_ppc.LOCK_PATH)
    rust_info = rust_ppc.verify_rust_toolchain(ROOT, lock)
    env = dict(os.environ, RUSTUP_TOOLCHAIN=rust_info["toolchain"])

    crate = ROOT / "examples" / "SheepCountRust"
    build_dir = ROOT / "build" / "first-app-rust" / "host-test"
    build_dir.mkdir(parents=True, exist_ok=True)

    subprocess.run(
        [
            "cargo",
            "test",
            "--manifest-path",
            str(crate / "Cargo.toml"),
            "--target-dir",
            str(build_dir / "cargo"),
            "--locked",
            "--offline",
        ],
        env=env,
        cwd=ROOT,
        check=True,
    )

    subprocess.run(
        [
            "cargo",
            "build",
            "--manifest-path",
            str(crate / "Cargo.toml"),
            "--target-dir",
            str(build_dir / "cargo"),
            "--release",
            "--locked",
            "--offline",
        ],
        env=env,
        cwd=ROOT,
        check=True,
    )

    lib_path = build_dir / "cargo" / "release" / "libsheep_count_rust.a"
    exe_path = build_dir / "sheep_count_rust_host"
    subprocess.run(
        [
            os.environ.get("CC", "cc"),
            "-std=c11",
            "-Wall",
            "-Wextra",
            "-Werror",
            str(ROOT / "tests" / "sheep_count_rust.c"),
            str(lib_path),
            "-o",
            str(exe_path),
        ],
        cwd=ROOT,
        check=True,
    )
    subprocess.run([str(exe_path)], cwd=ROOT, check=True)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
