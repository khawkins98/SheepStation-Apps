#!/usr/bin/env python3
"""Generate crisp, original 16x16 Classic Mac OS 9 toolbar icon suites for SheepWeb.

Outputs Rez blocks (`ics#`, `ics4`, `ics8`) using the standard 8-bit Mac OS
system palette rules (matching tools/artwork.py):
  - 6x6x6 RGB cube indices 0..215 (215 -> 255 black, 0 -> white)
  - 10 intermediate neutral system grays (gray-e..gray-1) at indices 245..254
  - Independent 1-bit mask inside `ics#` (32B image + 32B mask = 64B)

Usage:
  python3 tools/webview/gen_icons.py           # write apps/SheepWeb/SheepWebIcons.r
  python3 tools/webview/gen_icons.py --check   # verify file matches generator
"""
from __future__ import annotations

import argparse
from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parents[2]
OUT_PATH = ROOT / "apps" / "SheepWeb" / "SheepWebIcons.r"

# Palette key -> (palette_spec, 4-bit index, 1-bit mono)
# Classic Mac OS standard 4-bit CLUT ID 4 (matching tools/volume_icon.py):
#   0 white, 1 yellow, 2 orange, 3 red, 4 magenta, 5 purple, 6 blue, 7 cyan,
#   8 green, 9 dark green, 10 brown, 11 tan, 12 lt gray, 13 md gray, 14 dk gray, 15 black.
PALETTE: dict[str, tuple[str | tuple[int, int, int], int, int]] = {
    ".": ((5, 5, 5), 0, 0),          # transparent (mask=0)
    "W": ((5, 5, 5), 0, 0),          # pure white highlight (mask=1)
    "w": ("gray-e", 0, 0),           # soft highlight #EEEEEE
    "l": ("gray-d", 12, 0),          # light bevel #DDDDDD
    "s": ("gray-b", 12, 0),          # silver body #BBBBBB
    "m": ("gray-a", 13, 0),          # mid gray #AAAAAA
    "g": ("gray-8", 13, 1),          # medium-dark gray #888888
    "d": ("gray-5", 14, 1),          # dark graphite #555555
    "k": ("gray-2", 15, 1),          # near-black outline #222222
    "K": ((0, 0, 0), 15, 1),         # pure black
    # Restrained classic Mac accents
    "B": ((1, 2, 4), 6, 1),          # cobalt wave/door
    "b": ((2, 3, 5), 7, 1),          # sky highlight
    "c": ((0, 1, 3), 6, 1),          # deep navy edge
    "R": ((4, 1, 1), 3, 1),          # muted classic red
    "r": ((5, 2, 2), 2, 1),          # light red highlight
    "x": ((3, 0, 0), 10, 1),         # dark crimson shadow
    "T": ((3, 2, 1), 11, 1),         # warm chimney/door brown
    "G": ((1, 3, 2), 9, 1),          # classic Mac sage accent
    "a": ((2, 4, 3), 8, 0),          # soft sage highlight
}

# Eight original 16x16 icons (graphite outlines, upper-left lighting, clear mono shapes).
ICONS: list[tuple[int, str, list[str]]] = [
    (200, "Back", [
        "................",
        "................",
        ".......kk.......",
        "......kWk.......",
        ".....kWbk.......",
        "....kWbBkkkkkk..",
        "...kWbBBBBBBBwk.",
        "..kWbbbbbbbbbbwk",
        "..kBBBBBBBBBBsmk",
        "...kcBBBBBBBBdk.",
        "....kcBcccccck..",
        ".....kck.kkkkk..",
        "......kk........",
        ".......k........",
        "................",
        "................",
    ]),
    (201, "Forward", [
        "................",
        "................",
        ".......kk.......",
        ".......kWk......",
        ".......kbWk.....",
        "..kkkkkkbBWk....",
        ".kwBBBBBBBbWk...",
        "kwbbbbbbbbbbWk..",
        "kmsBBBBBBBBBBk..",
        ".kdBBBBBBBBck...",
        "..kccccccBck....",
        "..kkkkk.kck.....",
        "........kk......",
        "........k.......",
        "................",
        "................",
    ]),
    (202, "Reload", [
        "................",
        ".....kkkkkk.....",
        "...kkwbbbbwkk...",
        "..kwbBBccBBwsk..",
        "..kBck....kBBkk.",
        ".kBck......kBBWk",
        ".kck.......kWWbk",
        "..........kkkkkk",
        "kkkkkk..........",
        "kbWWk.......kck.",
        "kWBBk......kcBk.",
        ".kkBBk....kcBck.",
        "..ksBwBBccBBwk..",
        "...kkwbbbbwkk...",
        ".....kkkkkk.....",
        "................",
    ]),
    (203, "Stop", [
        "................",
        "....kkkkkkkk....",
        "...krrrrrrrrk...",
        "..krRWWrrWWRRk..",
        ".krRWWRRRRWWRRk.",
        ".kRRRWWRRWWRRRk.",
        ".kRRRRWWWWWWRRk.",
        ".kRRRRRWWWWRRRk.",
        ".kRRRRRWWWWRRRk.",
        ".kRRRRWWWWWWRRk.",
        ".kRRRWWRRWWRRRk.",
        ".kxRWWRRRRWWRxk.",
        "..kxRWWxxWWRxk..",
        "...kxxxxxxxxk...",
        "....kkkkkkkk....",
        "................",
    ]),
    (204, "Home", [
        "................",
        ".......kk..kk...",
        "......kWWkkTk...",
        ".....kWRRWkTk...",
        "....kWRRRWkTk...",
        "...kWRRRRRRTk...",
        "..kWRRRRRRRRxk..",
        ".kWRRRRRRRRRRxk.",
        "..kkWWWWWWWwsk..",
        "...kWWsssssdsk..",
        "...kWsbkWkkssk..",
        "...kWsskWBBssk..",
        "...kWsskWBBssk..",
        "...kWsskWBBssk..",
        "...kdddddddddk..",
        "................",
    ]),
    (205, "Audio On", [
        "................",
        "................",
        ".......kk...B...",
        "......kWk....B..",
        ".....kWWk..B..B.",
        "..kkkWWwk...B.B.",
        ".kWWsWWsk.B..B..",
        ".kWssWmsk..B.B.B",
        ".kWsmmmsk..B.B.B",
        ".ksmdmdsk.B..B..",
        "..kkkmdsk...B.B.",
        ".....kddk..B..B.",
        "......kdk....B..",
        ".......kk...B...",
        "................",
        "................",
    ]),
    (206, "Audio Muted", [
        "................",
        "................",
        ".......kk.......",
        "......kWk.......",
        ".....kWWk.RR..RR",
        "..kkkWWwk.rRRRRr",
        ".kWWsWWsk..RRRR.",
        ".kWssWmsk..rRRr.",
        ".kWsmmmsk..RRRR.",
        ".ksmdmdsk.rRRRRr",
        "..kkkmdsk.RR..RR",
        ".....kddk.......",
        "......kdk.......",
        ".......kk.......",
        "................",
        "................",
    ]),
    (207, "New Tab", [
        "................",
        "................",
        "......kkkk......",
        "......kWWk......",
        "......kWsk......",
        "......kWsk......",
        "..kkkkkWskkkkk..",
        "..kWWWWWWWsssk..",
        "..kWsssssssmdk..",
        "..kkkkksmkkkkk..",
        "......ksdk......",
        "......ksdk......",
        "......kddk......",
        "......kkkk......",
        "................",
        "................",
    ]),
]


def color_index_8bit(spec: str | tuple[int, int, int]) -> int:
    if isinstance(spec, str):
        nibble = spec.removeprefix("gray-")
        if len(nibble) != 1 or nibble not in "edba875421":
            raise ValueError(f"Invalid system gray: {spec}")
        return 245 + "edba875421".index(nibble)
    r, g, b = spec
    idx = 215 - r * 36 - g * 6 - b
    return 255 if idx == 215 else idx


def pack_bits(values: list[int], bits: int) -> bytes:
    per_byte = 8 // bits
    out = bytearray()
    for i in range(0, len(values), per_byte):
        b = 0
        for j in range(per_byte):
            b = (b << bits) | values[i + j]
        out.append(b)
    return bytes(out)


def format_rez(kind: str, res_id: int, blob: bytes, comment: str) -> str:
    lines = [f"data '{kind}' ({res_id}, purgeable) {{ /* {comment} */"]
    for i in range(0, len(blob), 32):
        lines.append(f'    $"{blob[i:i + 32].hex().upper()}"')
    lines.append("};")
    return "\n".join(lines)


def build_rez() -> str:
    sections = [
        "/* Generated by tools/webview/gen_icons.py. Do not edit by hand. */",
        "/* Original 16x16 Classic Mac OS 9 toolbar icon suites (IDs 200..207). */",
        "",
    ]
    for res_id, name, rows in ICONS:
        if len(rows) != 16:
            raise ValueError(f"Icon {res_id} ({name}) has {len(rows)} rows, expected 16")
        mono: list[int] = []
        mask: list[int] = []
        low4: list[int] = []
        hi8: list[int] = []
        for y, row in enumerate(rows):
            if len(row) != 16:
                raise ValueError(f"Icon {res_id} ({name}) row {y} has len {len(row)}, expected 16")
            for ch in row:
                if ch not in PALETTE:
                    raise ValueError(f"Icon {res_id} ({name}) unknown pixel key {ch!r}")
                spec, c4, c1 = PALETTE[ch]
                mono.append(c1)
                mask.append(0 if ch == "." else 1)
                low4.append(c4)
                hi8.append(0 if ch == "." else color_index_8bit(spec))
        sections.append(f"/* {res_id}: {name} */")
        sections.append(format_rez("ics#", res_id, pack_bits(mono + mask, 1), name))
        sections.append(format_rez("ics4", res_id, pack_bits(low4, 4), name))
        sections.append(format_rez("ics8", res_id, bytes(hi8), name))
        sections.append("")
    return "\n".join(sections)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check", action="store_true", help="verify generated file matches")
    args = parser.parse_args()
    text = build_rez()
    if args.check:
        if not OUT_PATH.exists():
            print(f"MISSING {OUT_PATH}", file=sys.stderr)
            return 1
        if OUT_PATH.read_text(encoding="utf-8") != text:
            print(f"STALE {OUT_PATH}; run python3 tools/webview/gen_icons.py", file=sys.stderr)
            return 1
        print(f"OK {OUT_PATH.relative_to(ROOT)} ({len(ICONS)} icon suites)")
        return 0
    OUT_PATH.write_text(text, encoding="utf-8")
    print(f"WROTE {OUT_PATH.relative_to(ROOT)} ({len(ICONS)} icon suites)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
