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


def verify(image, kind):
    volume = image[32768:]
    files = inventory(volume)
    meta, hashes = files["Icon\r"]
    assert meta[4:13] == b"iconMACS\x40"
    icon = binary(kind)
    length = struct.unpack_from(">I", icon, 87)[0]
    assert hashes == (
        sha256(b"").hexdigest(),
        sha256(icon[128 : 128 + length]).hexdigest(),
    )
    # In fresh hformat volumes, the parent-1 root record sorts first.
    word = lambda i: struct.unpack_from(">H", volume, i)[0]
    long = lambda i: struct.unpack_from(">I", volume, i)[0]
    tree = 512 * word(1052) + long(1044) * word(1174)
    first = tree + 512 * long(tree + 24)
    key = first + word(first + 510)
    root = key + ((volume[key] + 2) & ~1)
    assert long(key + 2) == 1 and long(root + 6) == 2 and word(root + 30) & 0x0400
    return files


if __name__ == "__main__":
    if len(sys.argv) > 1:
        verify(Path(sys.argv[1]).read_bytes(), "music")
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
            assert {k: len(v) for k, v in icons.items()} == {
                (tag, -16455): n for tag, n in sizes.items()
            }
            for (tag, _), pixels in icons.items():
                assert pixels not in seen[tag], (kind, tag)
                seen[tag].add(pixels)
    print("Distinct CD badges at 32 and 16 pixels in all three color depths")
