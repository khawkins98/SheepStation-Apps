"""Generic reference builder for Hybrid 1.0/1.1 apps (`make hybrid-app APP=<Name>`)."""
from __future__ import annotations

import argparse
from pathlib import Path
import re
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[2]
if str(ROOT) not in sys.path:
    sys.path.insert(0, str(ROOT))

from tools.hybrid import (
    FEAT_SURFACE,
    FORMAT_MAJOR,
    FORMAT_MINOR,
    FORMAT_V11_MINOR,
    MODULE_ABI_MAJOR,
    MODULE_ABI_MINOR,
    MODULE_ABI_V11_MINOR,
)
from tools.hybrid.hfs_image import build_hfs_disc
from tools.hybrid.pack import pack_hybrid_macbinary
from tools.hybrid.verify import verify_macbinary


_APP_NAME_RE = re.compile(r"^[A-Za-z0-9._-]+$")
_PROTECTED_ROOT_DIRS = frozenset({
    ".git",
    "apps",
    "examples",
    "kit",
    "tools",
    "tests",
    "docs",
})


def _parse_u16(value: str) -> int:
    """Parse a decimal or hex uint16 feature bitmask."""
    try:
        parsed = int(value, 0)
    except ValueError as exc:
        raise argparse.ArgumentTypeError(
            f"Expected decimal or hex integer in 0..0xFFFF, got {value!r}"
        ) from exc
    if parsed < 0 or parsed > 0xFFFF:
        raise argparse.ArgumentTypeError(
            f"Feature bitmask out of range (0..0xFFFF): {value!r}"
        )
    return parsed


def _validate_app_name(app_name: str) -> str:
    if app_name in (".", "..") or not _APP_NAME_RE.fullmatch(app_name):
        raise ValueError(
            f"Invalid app name {app_name!r}: expected a single safe segment matching ^[A-Za-z0-9._-]+$"
        )
    return app_name


def _validate_docker_build_dir(build_dir: Path) -> tuple[Path, str]:
    """Ensure Docker build-dir bind mount stays inside a safe subdirectory of ROOT."""
    resolved_root = ROOT.resolve()
    resolved_build = build_dir.resolve()
    if ":" in str(resolved_root) or ":" in str(resolved_build):
        raise ValueError(
            "Docker bind-mount paths must not contain ':' "
            f"(root={resolved_root}, build_dir={resolved_build})"
        )
    try:
        rel_build = resolved_build.relative_to(resolved_root)
    except ValueError as exc:
        raise ValueError(
            f"--build-dir must reside under {resolved_root} for Docker builds: {build_dir}"
        ) from exc
    if rel_build == Path("."):
        raise ValueError(
            f"--build-dir must be a subdirectory of {resolved_root}, not the repository root"
        )
    if rel_build.parts[0] in _PROTECTED_ROOT_DIRS:
        raise ValueError(
            f"--build-dir must not mount over source directory {rel_build.parts[0]!r}: {build_dir}"
        )
    return resolved_build, rel_build.as_posix()


def _resolve_app_dir(app_name: str) -> Path:
    _validate_app_name(app_name)
    for parent in ("examples", "apps"):
        cand = ROOT / parent / app_name
        if (cand / "CMakeLists.txt").is_file():
            return cand
    raise FileNotFoundError(f"Could not locate Hybrid app {app_name!r} under examples/ or apps/")


def _find_target_name(app_dir: Path, app_name: str) -> str:
    cmake = (app_dir / "CMakeLists.txt").read_text(encoding="utf-8")
    m = re.search(r"add_application\s*\(\s*([A-Za-z0-9_]+)", cmake)
    if m:
        return f"{m.group(1)}_APPL"
    return f"{app_name}_APPL"


def _build_retro68(app_dir: Path, build_dir: Path, target: str, app_name: str) -> Path:
    image = (ROOT / "tools/retro68.lock").read_text(encoding="utf-8").strip()
    resolved_root = ROOT.resolve()
    resolved_build, rel_build = _validate_docker_build_dir(build_dir)
    resolved_build.mkdir(parents=True, exist_ok=True)
    rel_app = app_dir.resolve().relative_to(resolved_root).as_posix()
    cmd = [
        "docker", "run", "--rm", "--pull=never",
        "--platform", "linux/amd64",
        "--network=none",
        "-v", f"{resolved_root}:/src:ro",
        "-v", f"{resolved_build}:/src/{rel_build}",
        "-w", "/src",
        image,
        "sh", "-ec",
        (
            'cmake -S "$1" -B "$2" '
            '-DCMAKE_TOOLCHAIN_FILE=/Retro68-build/toolchain/powerpc-apple-macos/cmake/retroppc.toolchain.cmake '
            '-DCMAKE_BUILD_TYPE=Release && '
            'cmake --build "$2" --parallel 2 --target "$3"'
        ),
        "_",
        f"/src/{rel_app}",
        f"/src/{rel_build}",
        target,
    ]
    subprocess.run(cmd, check=True)
    bin_name = target.removesuffix("_APPL") + ".bin"
    out_bin = resolved_build / bin_name
    if not out_bin.is_file():
        out_bin = resolved_build / f"{app_name}.bin"
    if not out_bin.is_file():
        raise FileNotFoundError(f"Expected Retro68 output missing under {resolved_build}")
    return out_bin


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("app", help="App directory name under examples/ or apps/")
    wasm_grp = parser.add_mutually_exclusive_group(required=True)
    wasm_grp.add_argument("--wasm", type=Path, help="Prebuilt .wasm module path")
    wasm_grp.add_argument("--payload", type=Path, help="Alias for --wasm")
    parser.add_argument("--package-id", default=None, help="Override package_id")
    parser.add_argument("--app-version", default="1.0.0")
    parser.add_argument("--required-features", type=_parse_u16, default=0)
    parser.add_argument("--optional-features", type=_parse_u16, default=0)
    parser.add_argument(
        "--format-minor",
        type=int,
        choices=(FORMAT_MINOR, FORMAT_V11_MINOR),
        default=None,
        help="Hybrid format minor version (auto-promotes to 1 when required/surface features or ABI 1.1 are used)",
    )
    parser.add_argument(
        "--module-abi-minor",
        type=int,
        choices=(MODULE_ABI_MINOR, MODULE_ABI_V11_MINOR),
        default=None,
        help="Hybrid module ABI minor version (defaults to resolved format minor)",
    )
    parser.add_argument("--requested-mem-mib", type=int, default=16)
    parser.add_argument("--output", type=Path, default=None, help="Output packaged MacBinary II .bin path")
    parser.add_argument("--build-dir", type=Path, default=None, help="Retro68 build directory")
    parser.add_argument("--hfs-image", type=Path, default=None, help="Optional wrapped HFS .dsk/.img output path")
    parser.add_argument("--volume-label", default=None, help="Optional HFS volume label for --hfs-image")
    parser.add_argument("--sign-key", type=Path, default=None)
    parser.add_argument("--publisher-id", default=None)
    parser.add_argument("--skip-docker", action="store_true")
    args = parser.parse_args(argv)

    req_feat = args.required_features
    opt_feat = args.optional_features
    fmt_minor = args.format_minor
    abi_minor = args.module_abi_minor

    if fmt_minor is None:
        if req_feat != 0 or (opt_feat & FEAT_SURFACE) != 0 or abi_minor == MODULE_ABI_V11_MINOR:
            fmt_minor = FORMAT_V11_MINOR
        else:
            fmt_minor = FORMAT_MINOR
    if abi_minor is None:
        abi_minor = MODULE_ABI_V11_MINOR if fmt_minor == FORMAT_V11_MINOR else MODULE_ABI_MINOR

    if fmt_minor == FORMAT_MINOR:
        if abi_minor == MODULE_ABI_V11_MINOR:
            parser.error("--format-minor 0 cannot be combined with --module-abi-minor 1")
        if req_feat != 0:
            parser.error("--format-minor 0 cannot be combined with non-zero --required-features")
        if (opt_feat & FEAT_SURFACE) != 0:
            parser.error("--format-minor 0 cannot be combined with FEAT_SURFACE (0x4) in --optional-features")

    app_dir = _resolve_app_dir(args.app)
    build_dir = args.build_dir if args.build_dir is not None else (ROOT / "build/hybrid-app" / args.app.lower())
    if not args.skip_docker:
        _validate_docker_build_dir(build_dir)
    out_bin = args.output if args.output is not None else (ROOT / "out/hybrid-app" / args.app / f"{args.app}.bin")

    target = _find_target_name(app_dir, args.app)
    if args.skip_docker:
        base_bin_path = build_dir / (target.removesuffix("_APPL") + ".bin")
        if not base_bin_path.is_file():
            raise FileNotFoundError(f"Missing prebuilt base binary: {base_bin_path}")
    else:
        base_bin_path = _build_retro68(app_dir, build_dir, target, args.app)

    wasm_path = args.wasm if args.wasm is not None else args.payload
    if not wasm_path.is_file():
        raise FileNotFoundError(f"Missing Wasm module: {wasm_path}")
    wasm = wasm_path.read_bytes()

    package_id = args.package_id or f"dev.sheepstation.{args.app.lower()}"
    packaged, _ = pack_hybrid_macbinary(
        base_bin_path.read_bytes(),
        wasm,
        package_id=package_id,
        app_version=args.app_version,
        name=args.app,
        format_major=FORMAT_MAJOR,
        format_minor=fmt_minor,
        module_abi_major=MODULE_ABI_MAJOR,
        module_abi_minor=abi_minor,
        required_features=req_feat,
        optional_features=opt_feat,
        requested_mem_mib=args.requested_mem_mib,
        sign_key=args.sign_key,
        publisher_id=args.publisher_id,
    )
    out_bin.parent.mkdir(parents=True, exist_ok=True)
    out_bin.write_bytes(packaged)
    ver = verify_macbinary(
        packaged,
        expected_major=FORMAT_MAJOR,
        expected_minor=fmt_minor,
        require_signed=args.sign_key is not None,
    )
    sig_note = f" signed={ver['publisher_id']}" if ver["signed"] else ""
    print(
        f"Built {out_bin}: id={ver['package_id']} format={ver['format_version']} "
        f"pef={ver['pef_length']} payload={ver['payload_length']} "
        f"digest={ver['canonical_package_digest']}{sig_note}"
    )
    if args.hfs_image is not None:
        volume_label = args.volume_label or args.app
        hfs_info = build_hfs_disc(
            packaged,
            args.hfs_image,
            app_name=args.app,
            volume_label=volume_label,
            expected_minor=fmt_minor,
            require_signed=args.sign_key is not None,
        )
        print(
            f"Wrapped {args.hfs_image}: label={volume_label!r} "
            f"format={hfs_info['format_version']} size={hfs_info['dsk_size']} "
            f"sha256={hfs_info['dsk_sha256']}"
        )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
