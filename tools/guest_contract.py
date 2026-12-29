"""Check or update the headers shared with SheepStation in kit/GuestTools.

    python3 tools/guest_contract.py --check
    python3 tools/guest_contract.py --sync /path/to/SheepStation [--commit REVISION]

SheepStation owns these files. Never edit the copies: change them there, raise
the version in its shared-headers.json, then sync the commit here.
"""
import argparse
import hashlib
import json
from pathlib import Path
import re
import subprocess

ROOT = Path(__file__).resolve().parents[1]
REPOSITORY = "https://github.com/khawkins98/SheepStation"
CANONICAL = "SheepShaver/tools/guest-tools-launcher"
SCHEMA = "sheepstation-guest-shared-headers/1"
HEADERS = ("gt_host_guard.h", "guest_tools_common.h")
SHARED = ("kGtSheepStationSig", "kGtSheepStationSig2", "kGtHostCallOpcode")
# SheepHybrid is exported as a standalone SDK, so it keeps its own opcode literal.
STANDALONE = "kit/SheepHybrid/SheepHybridMac.c"


def require(condition, message):
    if not condition:
        raise ValueError(message)


def check_record(raw, contents):
    """Match the version record to exactly the headers it describes."""
    record = json.loads(raw)
    require(isinstance(record, dict) and set(record) == {"schema", "version", "files"}
            and record["schema"] == SCHEMA, "shared-headers.json: unsupported schema")
    require(type(record["version"]) is int and record["version"] > 0,
            "shared-headers.json: bad version")
    require(record["files"] == {name: hashlib.sha256(contents[name]).hexdigest() for name in HEADERS},
            "shared-headers.json does not match the headers. Run --sync, never edit the copies.")
    return record["version"]


def tokens(text):
    """Return the integer values written in C source, ignoring comments and strings."""
    code = re.sub(r'/\*.*?\*/|//[^\n]*|"(?:\\.|[^"\\\n])*"', " ", text, flags=re.S)
    return [int(value, 16) for value in re.findall(r"\b0[xX]([0-9a-fA-F]+)[uUlL]*\b", code)]


def constants(guard):
    values = {}
    for name in SHARED:
        found = re.findall(rf"\b{name}\s*=\s*(0x[0-9a-fA-F]+)u?\b", guard)
        require(len(found) == 1, f"gt_host_guard.h: expected one {name}")
        values[name] = int(found[0], 16)
    return values


def check(root=ROOT):
    folder = root / "kit/GuestTools"
    expected = {*HEADERS, "shared-headers.json", "SOURCE"}
    present = {path.name for path in folder.iterdir()}
    require(present == expected, "kit/GuestTools: unexpected or missing "
            + ", ".join(sorted(present ^ expected)))
    contents = {name: (folder / name).read_bytes() for name in HEADERS}
    version = check_record((folder / "shared-headers.json").read_bytes(), contents)
    require(re.fullmatch(rf"repository {re.escape(REPOSITORY)}\ncommit [0-9a-f]{{40}}\n",
                         (folder / "SOURCE").read_text()), "kit/GuestTools/SOURCE: bad format")

    shared = constants(contents["gt_host_guard.h"].decode())
    standalone = root / STANDALONE
    require(tokens(standalone.read_text()).count(shared["kGtHostCallOpcode"]) == 1,
            f"{STANDALONE}: its opcode literal differs from kGtHostCallOpcode")
    for area in ("apps", "guest-tools", "kit", "updates"):
        for path in sorted((root / area).rglob("*.[ch]")):
            if path.parent == folder or path == standalone:
                continue
            copied = set(tokens(path.read_text(errors="replace"))) & set(shared.values())
            require(not copied, f"{path.relative_to(root)}: include gt_host_guard.h instead of "
                    + ", ".join(sorted(name for name in SHARED if shared[name] in copied)))
    return version


def sync(checkout, revision, root=ROOT):
    """Copy committed files only, so the copies always match the recorded commit."""
    def git(*args):
        return subprocess.check_output(["git", "-C", str(checkout), *args])

    commit = git("rev-parse", "--verify", revision + "^{commit}").decode().strip()
    raw = {name: git("show", f"{commit}:{CANONICAL}/{name}") for name in (*HEADERS, "shared-headers.json")}
    version = check_record(raw["shared-headers.json"], raw)
    folder = root / "kit/GuestTools"
    current = folder / "shared-headers.json"
    if current.exists():
        old = json.loads(current.read_text())
        require(version >= old["version"], f"refusing to go back from version {old['version']} to {version}")
        require(version > old["version"] or json.loads(raw["shared-headers.json"]) == old,
                f"the headers changed but the version is still {version}. Raise it in SheepStation.")
    folder.mkdir(parents=True, exist_ok=True)
    for name, data in raw.items():
        (folder / name).write_bytes(data)
    (folder / "SOURCE").write_text(f"repository {REPOSITORY}\ncommit {commit}\n")
    return version


def main():
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    action = parser.add_mutually_exclusive_group(required=True)
    action.add_argument("--check", action="store_true")
    action.add_argument("--sync", type=Path, metavar="CHECKOUT")
    parser.add_argument("--commit", default="HEAD", help="SheepStation revision to sync (default HEAD)")
    args = parser.parse_args()
    try:
        if args.sync:
            sync(args.sync, args.commit)
        print(f"Guest tools shared headers match version {check()}")
    except (OSError, ValueError, subprocess.CalledProcessError) as error:
        raise SystemExit(f"Guest tools shared headers: {error}")


if __name__ == "__main__":
    main()
