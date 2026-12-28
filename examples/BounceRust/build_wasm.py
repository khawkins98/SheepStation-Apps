"""Compile the zero-crate #![no_std] BounceRust engine to wasm32-unknown-unknown."""
from __future__ import annotations

import argparse
from pathlib import Path
import shutil
import subprocess

ROOT = Path(__file__).resolve().parents[2]
ENGINE_SRC = Path(__file__).resolve().parent / "engine" / "bounce.rs"
DEFAULT_OUT = ROOT / "build" / "bouncerust" / "bounce.wasm"

EXPORTS = (
    "sh_abi_version",
    "sh_alloc",
    "sh_free",
    "sh_dispatch",
    "sh_close",
    "sh_render_surface",
)


def has_wasm32_rustc() -> bool:
    """Return True if rustc is installed with the wasm32-unknown-unknown target library."""
    rustc = shutil.which("rustc")
    if rustc is None:
        return False
    try:
        proc = subprocess.run(
            [rustc, "--print", "sysroot"],
            capture_output=True,
            text=True,
            check=True,
        )
    except (OSError, subprocess.CalledProcessError):
        return False
    sysroot = Path(proc.stdout.strip())
    return (sysroot / "lib" / "rustlib" / "wasm32-unknown-unknown").is_dir()


def build_bounce_wasm(out_path: Path = DEFAULT_OUT) -> Path:
    """Compile bounce.rs offline with zero crates into a bounded wasm32 module."""
    if not has_wasm32_rustc():
        raise RuntimeError("rustc with wasm32-unknown-unknown target is not installed")
    out_path = Path(out_path)
    out_path.parent.mkdir(parents=True, exist_ok=True)
    cmd = [
        "rustc",
        "--target", "wasm32-unknown-unknown",
        "--crate-type", "cdylib",
        "-C", "opt-level=2",
        "-C", "panic=abort",
        "-C", "strip=symbols",
        "-C", "link-arg=--max-memory=4194304",
    ]
    for name in EXPORTS:
        cmd.extend(["-C", f"link-arg=--export={name}"])
    cmd.extend([str(ENGINE_SRC), "-o", str(out_path)])
    subprocess.run(cmd, check=True)
    return out_path


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", type=Path, default=DEFAULT_OUT, help="Output .wasm path")
    args = parser.parse_args()
    wasm_path = build_bounce_wasm(args.output)
    print(f"Built {wasm_path} ({wasm_path.stat().st_size} bytes)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
