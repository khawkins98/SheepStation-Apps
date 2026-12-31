#!/usr/bin/env python3
"""Turn cases.txt into the C table shared by the host and guest harnesses."""
from pathlib import Path
import sys

REASONS = {
    "oob": "CM_TRAP + trapMemoryOutOfBounds", "tableoob": "CM_TRAP + trapTableOutOfBounds",
    "nullfunc": "CM_TRAP + trapUninitializedElement",
    "signature": "CM_TRAP + trapIndirectCallTypeMismatch",
    "div0": "CM_TRAP + trapDivByZero", "overflow": "CM_TRAP + trapIntOverflow",
    "badconv": "CM_TRAP + trapInvalidConversion", "unreachable": "CM_TRAP + trapUnreachable",
    "stack": "CM_STACK",
}


def rows(text):
    for line in text.splitlines():
        fields = line.split("#", 1)[0].split()
        if fields:
            name, export, a, b, expected = fields
            yield name, export, int(a, 0) & 0xFFFFFFFF, int(b, 0) & 0xFFFFFFFF, expected


def main():
    source, output = map(Path, sys.argv[1:])
    cases = list(rows(source.read_text()))
    if len({c[0] for c in cases}) != len(cases):
        raise SystemExit("case names must be unique")
    lines = ["/* Generated from cases.txt. */", "static const struct cm_case {",
             "    const char *name; cm_export function; U32 a, b; int reason; U32 value;",
             "} cm_cases[] = {"]
    for name, export, a, b, expected in cases:
        value = int(expected[1:], 0) & 0xFFFFFFFF if expected.startswith("=") else 0
        reason = "CM_OK" if expected.startswith("=") else REASONS[expected]
        lines.append(f'    {{"{name}", m5_casesExport{len(export)}_{export}, 0x{a:x}u, 0x{b:x}u, '
                     f"{reason}, 0x{value:x}u}},")
    lines.append("};")
    output.write_text("\n".join(lines) + "\n")


if __name__ == "__main__":
    main()
