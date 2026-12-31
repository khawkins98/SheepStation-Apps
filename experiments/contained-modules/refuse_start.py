#!/usr/bin/env python3
"""Refuse a Wasm module that has a start function.

Creating an instance runs the start function. cm_open does that on the app's
own thread, where no stack limit is set and nothing can stop a loop, so a
mistake there would take the app down with it.
"""
from pathlib import Path
import sys

START_SECTION = 8


def section_ids(data):
    if data[:8] != b"\0asm\1\0\0\0":
        raise SystemExit("not a WebAssembly 1.0 module")
    at = 8
    while at < len(data):
        kind, size, shift = data[at], 0, 0
        while True:
            at += 1
            size |= (data[at] & 0x7F) << shift
            shift += 7
            if data[at] < 0x80:
                break
        yield kind
        at += 1 + size


if __name__ == "__main__":
    if START_SECTION in section_ids(Path(sys.argv[1]).read_bytes()):
        raise SystemExit(f"{sys.argv[1]}: refused, the module has a start function")
