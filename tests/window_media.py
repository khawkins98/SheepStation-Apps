"""Private read-only discs for isolated Mac OS 9.2.2 window tests."""
import argparse
import os
from pathlib import Path
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(root / "tools"))
from disc import wrap
from macbinary import prepare

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("test", choices=("overview",))
parser.parse_args()
build, label, filename = "overview", "Overview Lab", "Overview.iso"
apps = ["PaperDesk", "SheepOverview", "SheepEdit"]

folder = root / "build" / build
with tempfile.TemporaryDirectory() as work:
    def h(*args):
        subprocess.run(args, check=True, env=dict(os.environ, HOME=work))

    volume = Path(work) / "volume"
    volume.write_bytes(bytes(8 * 1024 * 1024))
    h("hformat", "-l", label, volume)
    try:
        for app in apps:
            source = Path(work) / (app + ".bin")
            binary = folder / ("SheepEditLab.bin" if app == "SheepEdit" else source.name)
            source.write_bytes(prepare(binary.read_bytes(), app))
            h("hcopy", "-m", source, ":" + app)
    finally:
        h("humount")
    with (folder / filename).open("xb") as output:
        output.write(wrap(volume.read_bytes(), label))
