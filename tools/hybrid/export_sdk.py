"""Export a 100% self-contained Hybrid 1.0 SDK snapshot to out/hybrid-sdk-1.0/."""
from __future__ import annotations

import argparse
import hashlib
import json
from pathlib import Path
import shutil
import sys

ROOT = Path(__file__).resolve().parents[2]
if str(ROOT) not in sys.path:
    sys.path.insert(0, str(ROOT))

from tools.hybrid import FORMAT_MAJOR, FORMAT_MINOR, MODULE_ABI_VERSION

# Exact generic SDK files to export (no internal build scripts, no app-specific code, no test keys).
EXPORT_FILES = (
    ("kit/SheepHybrid/SheepHybrid.h", "kit/SheepHybrid/SheepHybrid.h"),
    ("kit/SheepHybrid/SheepHybrid.c", "kit/SheepHybrid/SheepHybrid.c"),
    ("kit/SheepHybrid/SheepHybridMac.h", "kit/SheepHybrid/SheepHybridMac.h"),
    ("kit/SheepHybrid/SheepHybridMac.c", "kit/SheepHybrid/SheepHybridMac.c"),
    ("kit/SheepHybrid/SheepHybridCanvas.h", "kit/SheepHybrid/SheepHybridCanvas.h"),
    ("kit/SheepHybrid/SheepHybridCanvas.c", "kit/SheepHybrid/SheepHybridCanvas.c"),
    ("tools/catalog.py", "tools/catalog.py"),
    ("tools/disc.py", "tools/disc.py"),
    ("tools/hybrid/__init__.py", "tools/hybrid/__init__.py"),
    ("tools/hybrid/cfrg.py", "tools/hybrid/cfrg.py"),
    ("tools/hybrid/hfs_image.py", "tools/hybrid/hfs_image.py"),
    ("tools/hybrid/manifest.py", "tools/hybrid/manifest.py"),
    ("tools/hybrid/pack.py", "tools/hybrid/pack.py"),
    ("tools/hybrid/rsrc.py", "tools/hybrid/rsrc.py"),
    ("tools/hybrid/sign.py", "tools/hybrid/sign.py"),
    ("tools/hybrid/verify.py", "tools/hybrid/verify.py"),
    ("tools/retro68.lock", "retro68.lock"),
    ("tools/retro68.sh", "retro68.sh"),
    ("docs/SDK-QUICKSTART.md", "SDK-QUICKSTART.md"),
)

CONTRACT_SRC_DIR = ROOT / "tests/hybrid/contracts_v1_0"

FORBIDDEN_LEAK_TOKENS = (
    "SheepStation-Apps",
    "stage0_build",
    "stage1_build",
    "stage2_build",
    "stage4_build",
    "LabKit",
    "SheepKit",
    "SheepHybridUI",
    "SheepHybridShell",
)


def _sha256(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def _validate_out_dir(out_dir: Path, *, force: bool) -> Path:
    if out_dir.is_symlink():
        raise ValueError(f"Refusing to write SDK snapshot to symlink: {out_dir}")
    if out_dir == Path(".") or str(out_dir) == "/":
        raise ValueError(f"Refusing unsafe SDK snapshot destination: {out_dir}")
    resolved = out_dir.resolve()
    if resolved == resolved.parent or resolved == ROOT.resolve():
        raise ValueError(f"Refusing unsafe SDK snapshot destination: {resolved}")
    if resolved.exists():
        if not force:
            raise FileExistsError(
                f"Destination already exists: {out_dir} (pass --force to replace)"
            )
        if not resolved.is_dir():
            raise ValueError(f"Destination exists and is not a directory: {out_dir}")
        shutil.rmtree(resolved)
    resolved.mkdir(parents=True, exist_ok=True)
    return resolved


def export_sdk_snapshot(out_dir: Path, *, force: bool = False) -> dict:
    out_dir = _validate_out_dir(out_dir, force=force)

    # Copy explicit generic SDK files.
    for src_rel, dst_rel in EXPORT_FILES:
        src = ROOT / src_rel
        if not src.is_file():
            raise FileNotFoundError(f"Missing SDK source file: {src}")
        dst = out_dir / dst_rel
        dst.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(src, dst)

    # Empty marker so `tools` is a proper package in the exported snapshot.
    tools_init = out_dir / "tools/__init__.py"
    tools_init.write_text("", encoding="utf-8")

    # Copy frozen v1.0 contract docs, manifest, and fixtures.
    contracts_dst = out_dir / "contracts/v1.0"
    contracts_dst.mkdir(parents=True, exist_ok=True)
    for doc_name in ("package-format.md", "guest-protocol.md", "module-abi.md"):
        shutil.copy2(CONTRACT_SRC_DIR / "specs" / doc_name, contracts_dst / doc_name)
    shutil.copy2(
        CONTRACT_SRC_DIR / "fixtures/contracts_v1_0.json",
        contracts_dst / "contracts_v1_0.json",
    )
    shutil.copytree(
        CONTRACT_SRC_DIR / "fixtures/module",
        contracts_dst / "fixtures/module",
    )
    shutil.copytree(
        CONTRACT_SRC_DIR / "fixtures/package",
        contracts_dst / "fixtures/package",
    )
    shutil.copytree(
        CONTRACT_SRC_DIR / "fixtures/wire",
        contracts_dst / "fixtures/wire",
    )

    # Guard against accidental internal repo leaks in exported text files.
    text_suffixes = {".h", ".c", ".py", ".md", ".json", ".lock"}
    entries = []
    for path in sorted(p for p in out_dir.rglob("*") if p.is_file()):
        rel = path.relative_to(out_dir).as_posix()
        if path.suffix in text_suffixes:
            content = path.read_text(encoding="utf-8")
            for tok in FORBIDDEN_LEAK_TOKENS:
                if tok in content:
                    raise ValueError(f"Internal reference leak {tok!r} found in exported {rel}")
        entries.append({
            "path": rel,
            "bytes": path.stat().st_size,
            "sha256": _sha256(path),
        })

    manifest = {
        "schema": "sheepstation-hybrid-sdk-snapshot-v1",
        "sdk_version": f"{FORMAT_MAJOR}.{FORMAT_MINOR}",
        "contracts": {
            "package_format": f"{FORMAT_MAJOR}.{FORMAT_MINOR}",
            "guest_protocol": f"{FORMAT_MAJOR}.{FORMAT_MINOR}",
            "module_abi": f"{FORMAT_MAJOR}.{FORMAT_MINOR}",
            "module_abi_int": f"0x{MODULE_ABI_VERSION:08x}",
        },
        "file_count": len(entries),
        "total_bytes": sum(e["bytes"] for e in entries),
        "files": entries,
    }
    manifest_path = out_dir / "SDK-MANIFEST.json"
    manifest_path.write_text(json.dumps(manifest, indent=2, sort_keys=True) + "\n", encoding="utf-8")
    return manifest


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--out-dir",
        type=Path,
        default=ROOT / "out/hybrid-sdk-1.0",
        help="Destination directory for the standalone SDK snapshot",
    )
    parser.add_argument(
        "--force",
        action="store_true",
        help="Replace an existing destination directory",
    )
    args = parser.parse_args()
    manifest = export_sdk_snapshot(args.out_dir, force=args.force)
    print(
        f"Exported standalone Hybrid {manifest['sdk_version']} SDK to {args.out_dir}: "
        f"files={manifest['file_count']} bytes={manifest['total_bytes']} "
        f"manifest={args.out_dir / 'SDK-MANIFEST.json'}"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
