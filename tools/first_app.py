"""Put one standalone APPL on fresh optical media and check the final HFS bytes."""
import argparse
import os
from pathlib import Path
import re
import subprocess
import tempfile

from artwork_check import resources
from catalog import inventory
from disc import wrap
from macbinary import prepare
from verify import inspect_app, sha


NAME = "SheepCount"
CREATOR = b"Sct1"


def verify_icons(app_path, source_path):
    source = source_path.read_text()
    items = re.findall(r"data '(....)' \((\d+), purgeable\) \{([^}]+)\};", source)
    if len(items) != 9:
        raise ValueError(f"Expected 9 Finder resources in {source_path}, found {len(items)}")
    found = resources(app_path)
    for tag, num, block in items:
        expected = bytes.fromhex("".join(re.findall(r'"([A-F0-9]+)"', block)))
        if not expected or found.get((tag.encode("ascii"), int(num))) != expected:
            raise ValueError(f"{app_path} missing or changed {tag} {num}")
    for size, tags in ((32, (b"ICN#", b"icl4", b"icl8")), (16, (b"ics#", b"ics4", b"ics8"))):
        mono = found[(tags[0], 128)]
        mask = mono[size * size // 8 :]
        if (len(mono) != size * size // 4 or not any(mask) or all(v == 255 for v in mask)
                or any(v & ~m for v, m in zip(mono, mask))
                or len(found[(tags[1], 128)]) != size * size // 2
                or len(found[(tags[2], 128)]) != size * size):
            raise ValueError(f"Invalid {size}px Finder icon in {app_path}")


def verify(image, binary, name=NAME, creator=CREATOR):
    expected = inspect_app(binary, name, creator)
    files = inventory(image[64 * 512:])
    if set(files) != {name}:
        raise ValueError("Expected only the standalone app at the volume root")
    meta, forks = files[name]
    if (meta[4:12] != b"APPL" + creator or list(meta[12:14]) != expected["flags"]
            or forks != (expected["data"], expected["resource"])):
        raise ValueError("Application Finder metadata or fork mismatch")


def package_app(root: Path, name: str, creator: bytes, build_rel: str,
                out_rel: str | None = None, *, bundle: bool = False,
                icon_source: Path | None = None) -> Path:
    binary = (root / build_rel / f"{name}.bin").read_bytes()
    out = root / (out_rel or f"out/{build_rel.removeprefix('build/')}")
    out.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=out) as work:
        # Keep hfsutils' current volume private even during concurrent builds.
        env = dict(os.environ, HOME=work)
        app = Path(work) / f"{name}.bin"
        prepared = prepare(binary, name, bundle=bundle)
        app.write_bytes(prepared)
        if bundle and icon_source is not None:
            meta = inspect_app(prepared, name, creator)
            if meta["flags"][0] & 0x21 != 0x20:
                raise ValueError("Expected kHasBundle set and kHasBeenInited clear")
            verify_icons(app, icon_source)
        disk = Path(work) / f"{name}.dsk"
        with disk.open("xb") as f:
            f.truncate(4 * 1024 * 1024)
        subprocess.run(["hformat", "-l", f"{name} Demo", disk], env=env, check=True)
        try:
            subprocess.run(["hcopy", "-m", app, f":{name}"], env=env, check=True)
        finally:
            subprocess.run(["humount"], env=env, check=True)
        disk.write_bytes(wrap(disk.read_bytes(), f"{name} Demo"))
        image = disk.read_bytes()
        verify(image, prepared, name, creator)
        dest = out / disk.name
        disk.replace(dest)
        print(f"Verified {dest.relative_to(root)} SHA-256", sha(image))
        return dest


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--harbor-watch", action="store_true")
    mode.add_argument("--rust", action="store_true")
    mode.add_argument("--native-photo", action="store_true")
    mode.add_argument("--app", help="Custom application name inside build/<build-dir>/<APP>.bin")
    parser.add_argument("--creator", help="4-byte creator code for --app")
    parser.add_argument("--build-dir", help="Relative build directory for --app (default: build/rust-abi)")
    parser.add_argument("--out-dir", help="Relative output directory for --app (default: out/rust-abi)")
    args = parser.parse_args()
    root = Path(__file__).resolve().parents[1]
    if args.app:
        if not args.creator or len(args.creator.encode("ascii")) != 4:
            raise SystemExit("--app requires a 4-character ASCII --creator")
        package_app(
            root,
            args.app,
            args.creator.encode("ascii"),
            args.build_dir or "build/rust-abi",
            args.out_dir or "out/rust-abi",
        )
        return
    if args.harbor_watch:
        package_app(
            root,
            "HarborWatch",
            b"HbW1",
            "build/harbor-watch",
            "out/harbor-watch",
            bundle=True,
            icon_source=root / "apps/HarborWatch/Icons.r",
        )
    elif args.rust:
        package_app(root, "SheepCountRust", b"ScR1", "build/first-app-rust", "out/first-app-rust")
    elif args.native_photo:
        package_app(root, "NativePhoto", b"NPh9", "build/native-photo", "out/native-photo")
    else:
        package_app(root, NAME, CREATOR, "build/first-app", "out/first-app")


if __name__ == "__main__":
    main()
