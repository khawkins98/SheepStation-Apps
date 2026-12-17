"""Check both Finder sizes and the actual HFS root flags after packaging."""

from hashlib import sha256
from pathlib import Path
import struct
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from artwork_check import resources
from catalog import inventory
from volume_icon import BADGES, binary


def root_flags_offset(volume):
    # In fresh hformat volumes, the parent-1 root record sorts first.
    word = lambda i: struct.unpack_from(">H", volume, i)[0]
    long = lambda i: struct.unpack_from(">I", volume, i)[0]
    tree = 512 * word(1052) + long(1044) * word(1174)
    first = tree + 512 * long(tree + 24)
    key = first + word(first + 510)
    root = key + ((volume[key] + 2) & ~1)
    if long(key + 2) != 1 or long(root + 6) != 2:
        raise ValueError("Missing volume root record")
    return root + 30


def verify(image, kind):
    volume = image[32768:]
    files = inventory(volume)
    if "Icon\r" not in files:
        raise ValueError("Missing volume icon")
    meta, hashes = files["Icon\r"]
    if meta[4:13] != b"iconMACS\x40":
        raise ValueError("Invalid volume icon metadata")
    icon = binary(kind)
    length = struct.unpack_from(">I", icon, 87)[0]
    if hashes != (
        sha256(b"").hexdigest(),
        sha256(icon[128 : 128 + length]).hexdigest(),
    ):
        raise ValueError("Invalid volume icon forks")
    if not volume[root_flags_offset(volume)] & 0x04:
        raise ValueError("Missing root custom icon flag")
    return files


if __name__ == "__main__":
    if len(sys.argv) > 1:
        image = bytearray(Path(sys.argv[1]).read_bytes())
        verify(image, "music")
        # A valid icon file alone still leaves Finder showing a generic disc.
        image[32768 + root_flags_offset(image[32768:])] &= ~0x04
        try:
            verify(image, "music")
        except ValueError as exc:
            if str(exc) != "Missing root custom icon flag":
                raise
        else:
            raise RuntimeError("Accepted a disc without its custom icon flag")
    sizes = {
        b"ICN#": 256,
        b"icl4": 512,
        b"icl8": 1024,
        b"ics#": 64,
        b"ics4": 128,
        b"ics8": 256,
    }
    seen = {tag: set() for tag in sizes}
    with tempfile.TemporaryDirectory() as work:
        path = Path(work) / "icon.bin"
        for kind in BADGES:
            path.write_bytes(binary(kind))
            icons = resources(path)
            if {k: len(v) for k, v in icons.items()} != {
                (tag, -16455): n for tag, n in sizes.items()
            }:
                raise ValueError(f"Invalid volume icon resource family for {kind}")
            for (tag, _), pixels in icons.items():
                if pixels in seen[tag]:
                    raise ValueError(f"Duplicate {tag} pixels for {kind}")
                seen[tag].add(pixels)
    print("Distinct CD badges at 32 and 16 pixels in all three color depths")
