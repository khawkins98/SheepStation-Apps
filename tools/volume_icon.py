"""Original platinum CD faces for the classic Finder, in its indexed palettes."""

import binascii
import struct
from artwork import pack

# System 8-bit index, 4-bit fallback, monochrome ink. Reflected light
# uses the Finder's extra neutral shades between the RGB cube steps.
COLORS = {
    ".": (0, 0, 0),
    "w": (0, 0, 0),
    "k": (255, 15, 1),
    "b": (164, 6, 1),
    "B": (121, 7, 1),
    "s": (79, 7, 0),
    "g": (123, 8, 1),
    "l": (80, 8, 0),
    "p": (7, 11, 0),
    "y": (9, 1, 0),
    "h": (1, 0, 0),
    "o": (51, 2, 1),
    "r": (57, 3, 1),
}
COLORS.update(
    {
        str(i): (245 + i, c, int(i >= 5))
        for i, c in enumerate((0, 12, 12, 13, 13, 13, 14, 14, 15, 15))
    }
)

# Lower-right emblems. Redraw at small size to retain the silhouette.
BADGES = {
    "updates": (
        """
......kkk......
.....kwslk.....
....kwsslgk....
...kwssllggk...
..kwssllggggk..
.kwsslllgggggk.
kwslllllggggggk
kkkkklllggkkkkk
....klllggk....
....klllggk....
....klllggk....
....kllgggk....
....klggggk....
....kgggggk....
....kkkkkkk....""",
        """
...k...
..kwk..
.klggk.
kllgggk
kkklgkk
..klgk.
..kkkk.""",
    ),
    "apps": (
        """
.........kkkk...
.......kkwhyyk..
......kskyyyykk.
...kkk1kyyykyykk
..kwhhy4kyyyyhyk
.kwpwhyykoyyyhk.
kppphhyyykookk..
kppphyyyyyook...
.kppoyyyyoook...
.krooooooo4k....
..kk44kkk4k.....
..k13k.k13k.....
..kkk..kkk......""",
        """
....kkk.
..kkhykk
.kpyykyk
kppyyyk.
.krook..
..k.k...""",
    ),
    "depot": (
        """
......kkk......
....kkwhhkk....
..kkwhhoyyykk..
kkwhhoyyyhhyokk
kwhoyyyhhyyookk
kykkwhhyyokkoyk
kyyykkookkooyyk
khyyyykkooyyyok
khyyyyykyyyyork
kyyyyyykyyyorrk
kyywwyykyyoorrk
.kkwwyykyoorkk.
...kkyykorkk...
.....kkkkk.....""",
        """
..kkk..
.khoyk.
kyhhook
kyykork
kyykook
.kykok.
..kkk..""",
    ),
    "music": (
        """
...........kkk.
.......kkkkwsk.
...kkkkwsssssBk
...kwssssBBBbbk
...ksBBBbbkkkbk
...kbbkkk...kbk
...kbk......kbk
...kbk......kbk
...kbk....kkkBk
...kbk...kwsBBk
...kbk..ksBBBbk
.kkkBk..kBBbbk.
kwsBBk...kkkk..
ksBBbk.........
kBbbk..........
.kkk...........""",
        """
....kkk
.kkksBk
.kBbbbk
.kbkkbk
.kb.kbk
kkb.kBk
kBk.kk.
kk.....""",
    ),
    "tools": (
        """
..........kk...
.........k1k...
........k12k..k
........k13kkk4k
........k124454k
........k122345k
.......k133455k.
......k134kkk...
.....kw34k......
....kw34k.......
...kw34k........
..kw34k.........
.k013k..........
k1k34k..........
k234k...........
.kkk............""",
        """
.....k..
....k1.k
....k23k
...k34k.
..k34k..
.k34k...
k14k....
.kk.....""",
    ),
}


def face(kind, n):
    # A thin dark rim, concentric clear hub and opposing diffraction fans.
    small = n == 16
    radius = 7 if small else 14
    grid = [["."] * n for _ in range(n)]
    for j in range(n):
        for i in range(n):
            x, y = i - radius, j - radius
            d = x * x + y * y
            if d > radius * (radius + 1):
                continue
            light = 2 * x + 3 * y < 0
            c = "012233445"[max(0, min(8, 4 + (2 * x + 3 * y) * 4 // (5 * radius)))]
            if abs(x + y) < radius // 2:
                c = "w" if abs(x + y) <= radius // 6 else ("s" if x + y < 0 else "h")
            if abs(x - y) < radius // 2:
                c = "w" if abs(x - y) <= radius // 6 else ("p" if x - y < 0 else "s")
            if abs(x) < radius // 5 or abs(y) < radius // 5:
                c = "1" if light else "3"
            if not small and 145 <= d <= 164:
                c = "1" if light else "4"
            if d > (radius - 1) ** 2:
                c = "w" if light else "5"
            if d > radius * (radius - 1):
                c = "6" if light else "8"
            if d <= (7 if small else 29):
                c = "4" if light else "w"
            if d <= (5 if small else 21):
                c = "1" if light else "3"
            if d <= (2 if small else 10):
                c = "7" if light else "w"
            if d <= (0 if small else 4):
                c = "."
            grid[j][i] = c
    badge = BADGES[kind][small].split()
    left = n - max(map(len, badge))
    for j, line in enumerate(badge, n - len(badge)):
        for i, c in enumerate(line, left):
            if c != ".":
                grid[j][i] = c
    return "".join(map("".join, grid))


def family(kind):
    for n, tags in (
        (32, (b"ICN#", b"icl4", b"icl8")),
        (16, (b"ics#", b"ics4", b"ics8")),
    ):
        keys = face(kind, n)
        high, low, ink = map(list, zip(*(COLORS[c] for c in keys)))
        yield tags[0], pack(ink + [int(c != ".") for c in keys], 1)
        yield tags[1], pack(low, 4)
        yield tags[2], bytes(high)


def binary(kind):
    # Classic resource map with one unnamed resource per type.
    data = bytearray()
    types = bytearray(struct.pack(">H", 5))
    refs = bytearray()
    for tag, blob in family(kind):
        types.extend(struct.pack(">4sHH", tag, 0, 50 + len(refs)))
        refs.extend(struct.pack(">hhII", -16455, -1, len(data), 0))
        data.extend(struct.pack(">I", len(blob)) + blob)
    header = struct.pack(
        ">IIII", 256, 256 + len(data), len(data), 28 + len(types) + len(refs)
    )
    fork = (
        header.ljust(256, b"\0")
        + data
        + header
        + bytes(8)
        + struct.pack(">HH", 28, 150)
        + types
        + refs
    )
    mb = bytearray(128)
    mb[1:7] = b"\x05Icon\r"
    mb[65:74] = b"iconMACS\x40"
    struct.pack_into(">I", mb, 87, len(fork))
    mb[122:124] = bytes([129, 129])
    struct.pack_into(">H", mb, 124, binascii.crc_hqx(mb[:124], 0))
    return bytes(mb) + fork + bytes(-len(fork) % 128)


def install(h, home, kind):
    source = home / "Volume.bin"
    source.write_bytes(binary(kind))
    h("hcopy", "-m", source, ":Icon\r")
    h("hattrib", "+i", ":Icon\r")
