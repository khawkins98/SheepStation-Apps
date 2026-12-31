"""Check a guest tools bundle byte for byte. Standard library only, no build tree needed.

    python3 -I tools/guest_tools_verify.py out/guest-tools [--content-sha256 PIN]

Without a pin this proves only that the bundle agrees with itself. A pin from a
trusted source proves that it is complete and is the bundle that was reviewed.
No check authenticates provenance: it is what the builder claimed.
"""
import argparse
import binascii
import hashlib
import json
from pathlib import Path
import re
import stat

SCHEMA = "sheepstation-guest-apps/1"
CONTENT_KEYS = ("schema", "version", "toolchain", "shared_headers", "artifacts", "files")
ARTIFACT_KEYS = {"file", "type", "creator", "data_sha256", "resource_sha256", "file_sha256"}
HEX64 = re.compile(r"[0-9a-f]{64}")
PEF = b"Joy!peffpwpc"


def sha(data):
    return hashlib.sha256(data).hexdigest()


def content_sha256(manifest):
    """Hash everything except provenance, so a squash merge keeps the pin valid."""
    content = {key: manifest[key] for key in CONTENT_KEYS}
    return sha(json.dumps(content, sort_keys=True, separators=(",", ":")).encode("ascii"))


def require(condition, message):
    if not condition:
        raise ValueError(message)


def forks(data, name, ftype, creator):
    """Return both forks of a strict Retro68 MacBinary with nothing after them."""
    label = name.encode("mac_roman")
    require(len(data) >= 128 and data[0] == 0 and data[1] == len(label)
            and data[2:65] == label.ljust(63, b"\0"), f"{name}: not the expected MacBinary")
    require(data[65:73] == (ftype + creator).encode("mac_roman"), f"{name}: wrong type or creator")
    require(binascii.crc_hqx(data[:124], 0) == int.from_bytes(data[124:126], "big"),
            f"{name}: MacBinary header CRC mismatch")
    require(not any(data[120:122]), f"{name}: unsupported secondary header")
    size, resource_size = (int.from_bytes(data[at:at + 4], "big") for at in (83, 87))
    start = 128 + (size + 127) // 128 * 128
    require(size and resource_size and len(data) == start + (resource_size + 127) // 128 * 128,
            f"{name}: wrong length")
    require(not any(data[128 + size:start]) and not any(data[start + resource_size:]),
            f"{name}: data outside the forks")
    require(data[128:140] == PEF, f"{name}: not a PowerPC program")
    return data[128:128 + size], data[start:start + resource_size]


def is_digest(value):
    return isinstance(value, str) and HEX64.fullmatch(value) is not None


def no_duplicates(pairs):
    result = dict(pairs)
    require(len(result) == len(pairs), "bundle.json: duplicate key")
    return result


def verify(root, pin=None):
    """Return the manifest of an exact bundle, or raise ValueError."""
    root = Path(root)
    require(stat.S_ISDIR(root.lstat().st_mode), "the bundle is not a real directory")
    present, folders = set(), set()
    for path in root.rglob("*"):
        name, mode = path.relative_to(root).as_posix(), path.lstat().st_mode
        require(stat.S_ISREG(mode) or stat.S_ISDIR(mode), f"{name} is not a regular file or folder")
        (folders if stat.S_ISDIR(mode) else present).add(name)
    require("bundle.json" in present, "missing bundle.json")
    try:
        manifest = json.loads((root / "bundle.json").read_bytes(), object_pairs_hook=no_duplicates)
    except RecursionError:
        raise ValueError("bundle.json: nested too deeply") from None
    require(isinstance(manifest, dict)
            and set(manifest) == {*CONTENT_KEYS, "content_sha256", "provenance"},
            "bundle.json: unexpected keys")
    require(manifest["schema"] == SCHEMA, "bundle.json: unsupported schema")
    require(type(manifest["version"]) is int and manifest["version"] > 0, "bundle.json: bad version")
    require(isinstance(manifest["toolchain"], str)
            and re.fullmatch(r"sheepstation-retro68:[0-9a-f]{40}", manifest["toolchain"]),
            "bundle.json: bad toolchain")
    headers = manifest["shared_headers"]
    require(isinstance(headers, dict) and set(headers) == {"version", "files"}
            and type(headers["version"]) is int and headers["version"] > 0
            and isinstance(headers["files"], dict) and headers["files"]
            and all(re.fullmatch(r"[a-z_]+\.h", name) and is_digest(digest)
                    for name, digest in headers["files"].items()), "bundle.json: bad shared_headers")
    provenance = manifest["provenance"]
    require(isinstance(provenance, dict) and set(provenance) == {"repository", "commit", "dirty"}
            and isinstance(provenance["repository"], str)
            and re.fullmatch(r"https://github\.com/[A-Za-z0-9_.-]+/[A-Za-z0-9_.-]+", provenance["repository"])
            and isinstance(provenance["commit"], str)
            and re.fullmatch(r"[0-9a-f]{40}", provenance["commit"]) and provenance["commit"] != "0" * 40
            and type(provenance["dirty"]) is bool, "bundle.json: bad provenance")

    artifacts, files = manifest["artifacts"], manifest["files"]
    require(isinstance(artifacts, dict) and artifacts and isinstance(files, dict),
            "bundle.json: bad inventory")
    expected = {"bundle.json", *files}
    for key, entry in artifacts.items():
        require(isinstance(entry, dict) and set(entry) == ARTIFACT_KEYS
                and all(isinstance(value, str) for value in entry.values())
                and all(HEX64.fullmatch(entry[k]) for k in ARTIFACT_KEYS if k.endswith("sha256")),
                f"bundle.json: bad artifact {key}")
        require(re.fullmatch(r"[A-Za-z]+\.bin", entry["file"]) and entry["file"] not in expected,
                f"bundle.json: bad file name for {key}")
        expected.add(entry["file"])
    require("NOTICE.txt" in files, "bundle.json: no NOTICE.txt")
    for name, digest in files.items():
        require(name == "NOTICE.txt" or re.fullmatch(r"icons/[a-z_]+_icon\.r", name),
                f"bundle.json: unexpected file {name}")
        require(is_digest(digest), f"bundle.json: bad digest for {name}")
    require(present == expected, "inventory mismatch: " + ", ".join(sorted(present ^ expected)))
    require(folders == {name.rsplit("/", 1)[0] for name in expected if "/" in name},
            "unexpected folder in the bundle")

    require(manifest["content_sha256"] == content_sha256(manifest), "content_sha256 mismatch")
    require(pin is None or manifest["content_sha256"] == pin, "bundle does not match the pin")
    for name, digest in files.items():
        require(sha((root / name).read_bytes()) == digest, f"checksum mismatch for {name}")
    for entry in artifacts.values():
        data = (root / entry["file"]).read_bytes()
        require(sha(data) == entry["file_sha256"], f"checksum mismatch for {entry['file']}")
        data_fork, resource_fork = forks(data, entry["file"].removesuffix(".bin"),
                                         entry["type"], entry["creator"])
        require((sha(data_fork), sha(resource_fork))
                == (entry["data_sha256"], entry["resource_sha256"]),
                f"fork mismatch for {entry['file']}")
    return manifest


def main():
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("directory", type=Path)
    parser.add_argument("--content-sha256", metavar="PIN")
    args = parser.parse_args()
    try:
        manifest = verify(args.directory, args.content_sha256)
    except (OSError, ValueError) as error:
        # File names come from the bundle, so keep control characters off the terminal.
        text = "".join(c if c.isprintable() else "?" for c in str(error))
        raise SystemExit(f"Invalid guest tools bundle: {text}")
    checked = "matches the pin" if args.content_sha256 else "agrees with itself, NOT compared with a pin"
    print(f"Verified {len(manifest['artifacts'])} guest tool(s): {checked}")
    print(f"content_sha256 {manifest['content_sha256']}")
    source = manifest["provenance"]
    print(f"Claimed source, unauthenticated: {source['repository']} {source['commit']}"
          + (" with UNCOMMITTED changes" if source["dirty"] else ""))


if __name__ == "__main__":
    main()
