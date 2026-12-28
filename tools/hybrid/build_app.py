"""Generic reference builder for Hybrid 1.0 apps (`make hybrid-app APP=<Name>`)."""
from __future__ import annotations

import argparse
import importlib.util
from pathlib import Path
import re
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[2]
if str(ROOT) not in sys.path:
    sys.path.insert(0, str(ROOT))

from tools.hybrid import FEAT_VIEWPORT_TILES, FORMAT_MAJOR, FORMAT_MINOR
from tools.hybrid.pack import pack_hybrid_macbinary
from tools.hybrid.verify import verify_macbinary


_APP_NAME_RE = re.compile(r"^[A-Za-z0-9._-]+$")


def _validate_app_name(app_name: str) -> str:
    if app_name in (".", "..") or not _APP_NAME_RE.fullmatch(app_name):
        raise ValueError(
            f"Invalid app name {app_name!r}: expected a single safe segment matching ^[A-Za-z0-9._-]+$"
        )
    return app_name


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
    build_dir.mkdir(parents=True, exist_ok=True)
    rel_app = app_dir.relative_to(ROOT).as_posix()
    rel_build = build_dir.relative_to(ROOT).as_posix()
    cmd = [
        "docker", "run", "--rm", "--pull=never",
        "--platform", "linux/amd64",
        "--network=none",
        "-v", f"{ROOT}:/src:ro",
        "-v", f"{build_dir}:/src/{rel_build}",
        "-w", "/src",
        image,
        "sh", "-ec",
        (
            f"cmake -S /src/{rel_app} -B /src/{rel_build} "
            "-DCMAKE_TOOLCHAIN_FILE=/Retro68-build/toolchain/powerpc-apple-macos/cmake/retroppc.toolchain.cmake "
            "-DCMAKE_BUILD_TYPE=Release && "
            f"cmake --build /src/{rel_build} --parallel 2 --target {target}"
        ),
    ]
    subprocess.run(cmd, check=True)
    bin_name = target.removesuffix("_APPL") + ".bin"
    out_bin = build_dir / bin_name
    if not out_bin.is_file():
        out_bin = build_dir / f"{app_name}.bin"
    if not out_bin.is_file():
        raise FileNotFoundError(f"Expected Retro68 output missing under {build_dir}")
    return out_bin


def _load_module(path: Path, name: str):
    spec = importlib.util.spec_from_file_location(name, path)
    if spec is None or spec.loader is None:
        raise RuntimeError(f"Cannot load {path}")
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


def _default_wasm_for_app(app_dir: Path, app_name: str, variant: str) -> tuple[bytes, int]:
    lower = app_name.lower()
    builder_py = app_dir / f"{lower}_wasm.py"
    if not builder_py.is_file():
        raise FileNotFoundError(
            f"No --payload provided and no default builder found at {builder_py}"
        )
    mod = _load_module(builder_py, f"hybrid_app_{lower}_wasm")
    fn = getattr(mod, f"build_{lower}_wasm", None)
    if fn is None:
        raise AttributeError(f"{builder_py} missing build_{lower}_wasm()")
    if app_name == "ToneCheck":
        return fn(variant), FEAT_VIEWPORT_TILES
    return fn(), 0


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("app", help="App directory name under examples/ or apps/")
    parser.add_argument("--payload", type=Path, default=None, help="Explicit .wasm payload path")
    parser.add_argument("--package-id", default=None, help="Override package_id")
    parser.add_argument("--app-version", default="1.0.0")
    parser.add_argument("--optional-features", type=int, default=None)
    parser.add_argument("--requested-mem-mib", type=int, default=16)
    parser.add_argument("--variant", default="v1", help="Variant passed to apps like ToneCheck")
    parser.add_argument("--sign-key", type=Path, default=None)
    parser.add_argument("--publisher-id", default=None)
    parser.add_argument("--skip-docker", action="store_true")
    args = parser.parse_args()

    app_dir = _resolve_app_dir(args.app)
    build_dir = ROOT / "build/hybrid-app" / args.app.lower()
    out_dir = ROOT / "out/hybrid-app" / args.app
    out_dir.mkdir(parents=True, exist_ok=True)

    target = _find_target_name(app_dir, args.app)
    if args.skip_docker:
        base_bin_path = build_dir / (target.removesuffix("_APPL") + ".bin")
        if not base_bin_path.is_file():
            raise FileNotFoundError(f"Missing prebuilt base binary: {base_bin_path}")
    else:
        base_bin_path = _build_retro68(app_dir, build_dir, target, args.app)

    if args.payload is not None:
        wasm = args.payload.read_bytes()
        opt_feat = args.optional_features if args.optional_features is not None else 0
    else:
        wasm, default_feat = _default_wasm_for_app(app_dir, args.app, args.variant)
        opt_feat = args.optional_features if args.optional_features is not None else default_feat

    package_id = args.package_id or f"dev.sheepstation.{args.app.lower()}"
    packaged, _ = pack_hybrid_macbinary(
        base_bin_path.read_bytes(),
        wasm,
        package_id=package_id,
        app_version=args.app_version,
        name=args.app,
        format_major=FORMAT_MAJOR,
        format_minor=FORMAT_MINOR,
        module_abi_major=FORMAT_MAJOR,
        module_abi_minor=FORMAT_MINOR,
        optional_features=opt_feat,
        requested_mem_mib=args.requested_mem_mib,
        sign_key=args.sign_key,
        publisher_id=args.publisher_id,
    )
    out_bin = out_dir / f"{args.app}.bin"
    out_bin.write_bytes(packaged)
    ver = verify_macbinary(
        packaged,
        expected_major=FORMAT_MAJOR,
        expected_minor=FORMAT_MINOR,
        require_signed=args.sign_key is not None,
    )
    sig_note = f" signed={ver['publisher_id']}" if ver["signed"] else ""
    print(
        f"Built {out_bin}: id={ver['package_id']} format={ver['format_version']} "
        f"pef={ver['pef_length']} payload={ver['payload_length']} "
        f"digest={ver['canonical_package_digest']}{sig_note}"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
