"""Put one standalone APPL on fresh optical media and check the final HFS bytes."""
import argparse
import os
from pathlib import Path
import subprocess
import tempfile

from catalog import inventory
from disc import wrap
from macbinary import prepare
from verify import inspect_app, sha


NAME = "SheepCount"
CREATOR = b"Sct1"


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
    parser.add_argument("--harbor-watch", action="store_true")
    args = parser.parse_args()
    name, creator, target = ("HarborWatch", b"HbW1", "harbor-watch") if args.harbor_watch else (
        NAME, CREATOR, "first-app")
    root = Path(__file__).resolve().parents[1]
    binary = (root / f"build/{target}/{name}.bin").read_bytes()
    out = root / f"out/{target}"
    out.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=out) as work:
        # Keep hfsutils' current volume private even during concurrent builds.
        env = dict(os.environ, HOME=work)
        app = Path(work) / f"{name}.bin"
        app.write_bytes(prepare(binary, name))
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
        verify(image, binary, name, creator)
        disk.replace(out / disk.name)
        print(f"Verified out/{target}/{name}.dsk SHA-256", sha(image))


if __name__ == "__main__":
    main()
