"""Standalone builder for ToneCheck 1.0 v1 and v2 MacBinary II packages and optional HFS discs."""
from __future__ import annotations

import argparse
import hashlib
import json
from pathlib import Path
import struct
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[2]
if str(ROOT) not in sys.path:
    sys.path.insert(0, str(ROOT))

from examples.ToneCheck.tonecheck_wasm import VARIANTS, build_tonecheck_wasm, probe_wasm_in_jsc
from tools.hybrid.hfs_image import build_hfs_disc
from tools.hybrid.pack import pack_hybrid_macbinary
from tools.hybrid.rsrc import get_resource, parse_macbinary, parse_resource_fork
from tools.hybrid.verify import verify_hfs_disc, verify_macbinary

FORMAT_MAJOR_V10 = 1
FORMAT_MINOR_V10 = 0
MODULE_ABI_MAJOR_V10 = 1
MODULE_ABI_MINOR_V10 = 0
OPT_FEAT_VIEWPORT_TILES = 0x0001
EXPECTED_SIZE_BYTES = 16 * 1024 * 1024
PACKAGE_ID = "dev.sheepstation.tonecheck"
APP_VERSIONS = {"v1": "1.0.1", "v2": "1.0.2"}


def build_base_with_retro68(build_dir: Path) -> Path:
    """Compile examples/ToneCheck to PPC CFM MacBinary II using pinned Retro68 Docker (--network=none)."""
    image = (ROOT / "tools/retro68.lock").read_text(encoding="utf-8").strip()
    build_dir.mkdir(parents=True, exist_ok=True)
    cmd = [
        "docker", "run", "--rm", "--pull=never",
        "--platform", "linux/amd64",
        "--network=none",
        "-v", f"{ROOT}:/src:ro",
        "-v", f"{build_dir}:/src/build/tonecheck",
        "-w", "/src",
        image,
        "sh", "-ec",
        (
            "cmake -S /src/examples/ToneCheck -B /src/build/tonecheck "
            "-DCMAKE_TOOLCHAIN_FILE=/Retro68-build/toolchain/powerpc-apple-macos/cmake/retroppc.toolchain.cmake "
            "-DCMAKE_BUILD_TYPE=Release && "
            "cmake --build /src/build/tonecheck --parallel 2 --target ToneCheck_APPL"
        ),
    ]
    subprocess.run(cmd, check=True)
    out_bin = build_dir / "ToneCheck.bin"
    if not out_bin.is_file():
        raise FileNotFoundError(f"Expected Retro68 output missing: {out_bin}")
    return out_bin


def read_size_resource(macbinary_bytes: bytes) -> tuple[int, int]:
    mb = parse_macbinary(macbinary_bytes, strict_length=False)
    _, entries = parse_resource_fork(mb.rsrc_fork)
    size_entry = get_resource(entries, b"SIZE", -1)
    if size_entry is None or len(size_entry.data) < 10:
        raise ValueError("Missing or truncated 'SIZE' (-1) resource")
    preferred, minimum = struct.unpack_from(">II", size_entry.data, 2)
    return preferred, minimum


def build_variants(
    base_bin_path: Path,
    out_dir: Path,
    *,
    write_dsk: bool = False,
) -> dict:
    """Emit ToneCheck-v1.bin and ToneCheck-v2.bin (and optional .dsk) and verify strictly."""
    input_bin = base_bin_path.read_bytes()
    pref_bytes, min_bytes = read_size_resource(input_bin)
    if pref_bytes != EXPECTED_SIZE_BYTES or min_bytes != EXPECTED_SIZE_BYTES:
        raise ValueError(
            f"Unexpected SIZE (-1): preferred={pref_bytes}, min={min_bytes} (expected {EXPECTED_SIZE_BYTES})"
        )

    out_dir.mkdir(parents=True, exist_ok=True)
    results = {}

    for variant in VARIANTS:
        wasm = build_tonecheck_wasm(variant)
        wasm_path = out_dir / f"ToneCheck-{variant}.wasm"
        wasm_path.write_bytes(wasm)
        probe = probe_wasm_in_jsc(wasm_path, tone_level=2)
        if probe["respFnv"] != probe["tileFnv"]:
            raise ValueError(f"{variant}: dispatch/tile FNV mismatch: {probe}")

        app_name = f"ToneCheck {variant}"
        packaged, pack_info = pack_hybrid_macbinary(
            input_bin,
            wasm,
            package_id=PACKAGE_ID,
            app_version=APP_VERSIONS[variant],
            name=app_name,
            format_major=FORMAT_MAJOR_V10,
            format_minor=FORMAT_MINOR_V10,
            module_abi_major=MODULE_ABI_MAJOR_V10,
            module_abi_minor=MODULE_ABI_MINOR_V10,
            optional_features=OPT_FEAT_VIEWPORT_TILES,
        )
        bin_path = out_dir / f"ToneCheck-{variant}.bin"
        bin_path.write_bytes(packaged)
        ver = verify_macbinary(packaged, expected_major=FORMAT_MAJOR_V10, expected_minor=FORMAT_MINOR_V10)
        if ver["payload_sha256"] != pack_info["payload_sha256"]:
            raise ValueError(f"{variant}: payload SHA mismatch after pack")

        entry = {
            "variant": variant,
            "package_id": PACKAGE_ID,
            "app_version": APP_VERSIONS[variant],
            "wasm_path": str(wasm_path),
            "wasm_size": len(wasm),
            "wasm_sha256": hashlib.sha256(wasm).hexdigest(),
            "tile_fnv1a32_tone2": probe["tileFnv"],
            "avg_rgb_tone2": [probe["avgR"], probe["avgG"], probe["avgB"]],
            "bin_path": str(bin_path),
            "bin_sha256": ver["bin_sha256"],
            "pef_length": ver["pef_length"],
            "payload_offset": ver["payload_offset"],
            "canonical_package_digest": ver["canonical_package_digest"],
        }

        if write_dsk:
            dsk_dir = ROOT / "out/tonecheck"
            dsk_dir.mkdir(parents=True, exist_ok=True)
            dsk_path = dsk_dir / f"ToneCheck-{variant}.dsk"
            build_hfs_disc(packaged, dsk_path, app_name=app_name, volume_label=f"ToneCheck {variant}")
            dver = verify_hfs_disc(dsk_path.read_bytes(), app_name=app_name, expected_major=FORMAT_MAJOR_V10, expected_minor=FORMAT_MINOR_V10)
            if dver["canonical_package_digest"] != ver["canonical_package_digest"]:
                raise ValueError(f"{variant}: digest mismatch between .bin and .dsk")
            entry["dsk_path"] = str(dsk_path)
            entry["dsk_sha256"] = dver["dsk_sha256"]

        results[variant] = entry
        print(
            f"[{variant}] wasm={len(wasm)} B sha={entry['wasm_sha256'][:16]} "
            f"tile_fnv_t2={probe['tileFnv']} pkg_dig={ver['canonical_package_digest'][:16]} PASS"
        )

    if results["v1"]["wasm_sha256"] == results["v2"]["wasm_sha256"]:
        raise ValueError("v1 and v2 Wasm SHA-256 must differ")
    if results["v1"]["canonical_package_digest"] == results["v2"]["canonical_package_digest"]:
        raise ValueError("v1 and v2 canonical package digests must differ")
    if results["v1"]["tile_fnv1a32_tone2"] == results["v2"]["tile_fnv1a32_tone2"]:
        raise ValueError("v1 and v2 tile checksums must differ")

    summary = {"format_version": "1.0", "module_abi_version": "1.0", "variants": results}
    manifest_path = out_dir / "tonecheck_manifest.json"
    manifest_path.write_text(json.dumps(summary, indent=2, sort_keys=True) + "\n", encoding="utf-8")
    return summary


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build-dir", type=Path, default=ROOT / "build/tonecheck")
    parser.add_argument("--skip-docker", action="store_true")
    parser.add_argument("--dsk", action="store_true", help="Also wrap .bin outputs into HFS .dsk images")
    args = parser.parse_args()

    if args.skip_docker:
        base_bin = args.build_dir / "ToneCheck.bin"
        if not base_bin.is_file():
            raise FileNotFoundError(f"Base binary missing (--skip-docker): {base_bin}")
    else:
        base_bin = build_base_with_retro68(args.build_dir)

    build_variants(base_bin, args.build_dir, write_dsk=args.dsk)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
