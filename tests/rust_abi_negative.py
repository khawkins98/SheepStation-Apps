"""Verify compile-time and boundary rejection for invalid Rust/SheepKit ABI fixtures."""
from __future__ import annotations

import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import rust_ppc

FIXTURES_DIR = ROOT / "tests" / "rust_abi_negative"


def _expect_abi_reject(fixture: Path, expected_pattern: str) -> None:
    try:
        rust_ppc.verify_rust_abi_surface([fixture], root=ROOT)
    except rust_ppc.AbiSignatureError as exc:
        msg = str(exc)
        if not re.search(expected_pattern, msg, re.IGNORECASE):
            raise AssertionError(
                f"{fixture.name}: rejected with unexpected error {msg!r} "
                f"(expected /{expected_pattern}/)"
            ) from exc
        print(f"Rejected {fixture.name}: {msg}")
        return
    raise AssertionError(f"{fixture.name} unexpectedly passed ABI signature guard")


def _expect_layout_compile_reject(fixture: Path) -> None:
    lock = rust_ppc.load_lock(rust_ppc.LOCK_PATH)
    target_path = rust_ppc.verify_target_spec(ROOT, lock)
    rust_info = rust_ppc.verify_rust_toolchain(ROOT, lock)
    env = dict(os.environ, RUSTUP_TOOLCHAIN=rust_info["toolchain"])
    for key in ("RUSTFLAGS", "CARGO_ENCODED_RUSTFLAGS", "RUSTC_WRAPPER"):
        env.pop(key, None)

    with tempfile.TemporaryDirectory() as tmp:
        work = Path(tmp)
        src_dir = work / "src"
        src_dir.mkdir()
        (work / "Cargo.toml").write_text(
            '[package]\nname = "bad-layout-fsspec"\nversion = "0.1.0"\nedition = "2021"\n',
            encoding="utf-8",
        )
        (src_dir / "lib.rs").write_text(fixture.read_text(encoding="utf-8"), encoding="utf-8")

        target_cache = ROOT / "build" / "rust-abi" / "rust-target"
        cmd = [
            "cargo",
            "check",
            "--manifest-path",
            str(work / "Cargo.toml"),
            "--target-dir",
            str(target_cache if target_cache.is_dir() else (work / "target")),
            "--target",
            str(target_path),
            "-Zjson-target-spec",
            "-Zbuild-std=core",
        ]
        proc = subprocess.run(cmd + ["--offline"], env=env, capture_output=True, text=True)
        if proc.returncode == 0:
            raise AssertionError(f"{fixture.name} unexpectedly compiled cleanly")
        combined = proc.stdout + "\n" + proc.stderr
        if "offline" in combined.lower() and "cache" in combined.lower():
            proc = subprocess.run(cmd, env=env, capture_output=True, text=True)
            if proc.returncode == 0:
                raise AssertionError(f"{fixture.name} unexpectedly compiled cleanly")
            combined = proc.stdout + "\n" + proc.stderr
        if "evaluation of constant value failed" not in combined and "assertion failed" not in combined:
            raise AssertionError(
                f"{fixture.name} failed for unexpected reason:\n{combined}"
            )
        print(f"Rejected {fixture.name} at compile time (const layout assertion failed)")


def main() -> int:
    # Positive check on SheepKitRust public ABI surface.
    rust_ppc.verify_rust_abi_surface(
        [
            ROOT / "examples" / "SheepKitRust" / "src" / "lib.rs",
            ROOT / "examples" / "SheepKitRust" / "src" / "layout.rs",
        ],
        root=ROOT,
    )

    _expect_abi_reject(FIXTURES_DIR / "bad_byval_arg.rs", r"by-value aggregate argument.*Point")
    _expect_abi_reject(FIXTURES_DIR / "bad_byval_ret.rs", r"by-value aggregate return.*Rect")
    _expect_abi_reject(FIXTURES_DIR / "bad_byval_cb.rs", r"callback.*EventRecord")
    _expect_layout_compile_reject(FIXTURES_DIR / "bad_layout_fsspec.rs")

    print("All 4 negative Rust ABI / layout fixtures rejected cleanly")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
