"""Rebuild the dictionary in isolation and check the advertised wire protocol."""
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parents[1]
suites = {
    "SheepDisk/Disk.r": ("AtL1", {"show"}, {"mapf": b"alis", "diff": b"fss ", "scan": b"fss "}),
    "SheepMonitor/Monitor.r": ("MnL1", set(), {}),
    "SheepCommander/Commander.r": ("CmD1", set(), {"lfol": b"alis", "rfol": b"alis"}),
}
with tempfile.TemporaryDirectory() as work:
    for name in suites:
        dest = Path(work) / "apps" / name
        dest.parent.mkdir(parents=True)
        shutil.copy(root / "apps" / name, dest)
    script = Path(work) / "tools" / "record_dictionary.py"
    script.parent.mkdir()
    shutil.copy(root / "tools" / script.name, script)
    subprocess.run([sys.executable, script], check=True)
    for name in suites:
        assert (Path(work) / "apps" / name).read_bytes() == (root / "apps" / name).read_bytes()


def read(length):
    global offset
    result = data[offset:offset + length]
    assert len(result) == length
    offset += length
    return result


def word():
    return int.from_bytes(read(2), "big")


def string():
    return read(read(1)[0])


def align():
    if offset % 2:
        assert read(1) == b"\0"


for name, (suite, private, arguments) in suites.items():
    resource = root / "apps" / name
    data = bytes.fromhex("".join(re.findall(r'\$"([0-9A-F]+)"', resource.read_text())))
    offset = 0
    assert [word() for _ in range(4)] == [256, 0, 0, 1]
    assert string() and string()
    align()
    assert read(4) == suite.encode() and word() == word() == 1
    public = {}
    for _ in range(word()):
        name = string()
        assert name and string()
        align()
        assert read(4) == suite.encode()
        key = read(4).decode("ascii")
        assert key not in public and read(4) == b"TEXT" and string()
        align()
        assert word() == 0
        arg = read(4)
        assert arg == arguments.get(key, b"null")
        assert bool(string()) == (arg != b"null")
        align()
        assert word() == word() == 0
        public[key] = name
    assert read(6) == bytes(6) and offset == len(data)
    handlers = (resource.parent / "Events.h").read_text().split("verbs[]={")[1].split("}")[0]
    keys = re.findall(r"'(.{4})'", handlers)
    assert len(keys) == len(set(keys)) == len(public) + len(private)
    assert set(public) | private == set(keys)
    if suite == "CmD1":
        assert set(public) == {"left", "rght", "lfol", "rfol", "rfsh", "stat"}
    assert set(arguments) <= set(public)
    print(f"Verified {len(public)} public commands in {suite}")
