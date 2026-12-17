"""Put just the tutorial APPL on fresh optical media and check the final HFS bytes."""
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


def verify(image, binary):
    expected = inspect_app(binary, NAME, CREATOR)
    files = inventory(image[64 * 512:])
    if set(files) != {NAME}:
        raise ValueError("Expected only the tutorial app at the volume root")
    meta, forks = files[NAME]
    if (meta[4:12] != b"APPL" + CREATOR or list(meta[12:14]) != expected["flags"]
            or forks != (expected["data"], expected["resource"])):
        raise ValueError("Tutorial Finder metadata or fork mismatch")


def main():
    root = Path(__file__).resolve().parents[1]
    binary = (root / f"build/first-app/{NAME}.bin").read_bytes()
    out = root / "out/first-app"
    out.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=out) as work:
        # Keep hfsutils' current volume private even during concurrent builds.
        env = dict(os.environ, HOME=work)
        app = Path(work) / f"{NAME}.bin"
        app.write_bytes(prepare(binary, NAME))
        disk = Path(work) / f"{NAME}.dsk"
        with disk.open("xb") as f:
            f.truncate(4 * 1024 * 1024)
        subprocess.run(["hformat", "-l", f"{NAME} Demo", disk], env=env, check=True)
        try:
            subprocess.run(["hcopy", "-m", app, f":{NAME}"], env=env, check=True)
        finally:
            subprocess.run(["humount"], env=env, check=True)
        disk.write_bytes(wrap(disk.read_bytes(), f"{NAME} Demo"))
        image = disk.read_bytes()
        verify(image, binary)
        disk.replace(out / disk.name)
        print(f"Verified out/first-app/{NAME}.dsk SHA-256", sha(image))


if __name__ == "__main__":
    main()
