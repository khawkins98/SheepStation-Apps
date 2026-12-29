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


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--harbor-watch", action="store_true")
    mode.add_argument("--rust", action="store_true")
    args = parser.parse_args()
    if args.harbor_watch:
        name, creator, target = "HarborWatch", b"HbW1", "harbor-watch"
    elif args.rust:
        name, creator, target = "SheepCountRust", b"ScR1", "first-app-rust"
    else:
        name, creator, target = NAME, CREATOR, "first-app"
    root = Path(__file__).resolve().parents[1]
    binary = (root / f"build/{target}/{name}.bin").read_bytes()
    out = root / f"out/{target}"
    out.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=out) as work:
        # Keep hfsutils' current volume private even during concurrent builds.
        env = dict(os.environ, HOME=work)
        app = Path(work) / f"{name}.bin"
        prepared = prepare(binary, name, bundle=args.harbor_watch)
        app.write_bytes(prepared)
        if args.harbor_watch:
            meta = inspect_app(prepared, name, creator)
            if meta["flags"][0] & 0x21 != 0x20:
                raise ValueError("Expected kHasBundle set and kHasBeenInited clear")
            verify_icons(app, root / "apps/HarborWatch/Icons.r")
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
        disk.replace(out / disk.name)
        print(f"Verified out/{target}/{name}.dsk SHA-256", sha(image))


if __name__ == "__main__":
    main()
