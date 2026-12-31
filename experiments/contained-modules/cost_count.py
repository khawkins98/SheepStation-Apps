#!/usr/bin/env python3
"""Run cost_bench XCOFF files in Unicorn and count executed instructions."""
from pathlib import Path
import struct
import sys

from unicorn import UC_ARCH_PPC, UC_HOOK_CODE, UC_MODE_32, UC_MODE_BIG_ENDIAN, Uc
from unicorn import ppc_const as ppc

ARMS = ("unchecked", "stock", "narrow", "entry", "all", "depth")
# name, index in cost_bench.c, a, b, expected result from cases.txt
WORK = (("work: loops, one call", 0, 1, 4, 0x708394), ("calls: 1973 tiny calls", 1, 15, 0, 610),
        ("recurse: 201 nested calls", 2, 200, 1, 0xCF4A6539), ("edit: one short loop", 3, 4096, 1, 4096))
STACK_TOP, STOP = 0x7FF00000, 0x7FF80000


def load(path):
    data = path.read_bytes()
    _, sections, _, symbols, count, _, _ = struct.unpack(">HHiiiHH", data[:20])
    uc = Uc(UC_ARCH_PPC, UC_MODE_32 | UC_MODE_BIG_ENDIAN)
    uc.mem_map(0, 0x7F000000 & ~0xFFFFFF)
    uc.mem_map(STACK_TOP - 0x100000, 0x200000)
    opthdr = struct.unpack(">H", data[16:18])[0]
    for i in range(sections):
        at = 20 + opthdr + 40 * i
        _, _, address, size, offset = struct.unpack(">8sIIII", data[at:at + 24])
        if offset and address + size < 0x7E000000 and size:
            uc.mem_write(address, data[offset:offset + size])
    strings = symbols + 18 * count
    found, i = {}, 0
    while i < count:
        entry = data[symbols + 18 * i:symbols + 18 * i + 18]
        if entry[:4] == b"\0\0\0\0":
            start = strings + struct.unpack(">I", entry[4:8])[0]
            name = data[start:data.index(b"\0", start)].decode()
        else:
            name = entry[:8].rstrip(b"\0").decode()
        found.setdefault(name, struct.unpack(">I", entry[8:12])[0])
        i += 1 + entry[17]
    return uc, found


def word(uc, address):
    return struct.unpack(">I", uc.mem_read(address, 4))[0]


def call(uc, descriptor, fail):
    entry, toc = word(uc, descriptor), word(uc, descriptor + 4)
    uc.reg_write(ppc.UC_PPC_REG_1, STACK_TOP)
    uc.reg_write(ppc.UC_PPC_REG_2, toc)
    uc.reg_write(ppc.UC_PPC_REG_LR, STOP)
    total = [0]

    def step(_uc, address, _size, _data):
        total[0] += 1
        if address == fail:
            raise SystemExit("a check failed during the benchmark")
    hook = uc.hook_add(UC_HOOK_CODE, step)
    uc.emu_start(entry, STOP)
    uc.hook_del(hook)
    return total[0]


def main():
    folder = Path(sys.argv[1])
    print("| Work | " + " | ".join(ARMS) + " |")
    print("|---|" + "---:|" * len(ARMS))
    rows = {name: [] for name, *_ in WORK}
    for arm in ARMS:
        uc, symbols = load(folder / f"{arm}.xcoff")
        table = symbols["bench_exports"]
        opened, called, bench, failed = (word(uc, table + 4 * i) for i in range(4))
        fail = word(uc, failed)
        call(uc, opened, fail)
        for name, index, a, b, expected in WORK:
            uc.mem_write(bench, struct.pack(">IIII", index, a, b, 0))
            count = call(uc, called, fail)
            got = word(uc, bench + 12)
            if got != expected:
                raise SystemExit(f"{arm} {name}: got {got:#x}, expected {expected:#x}")
            rows[name].append(count)
    for name, counts in rows.items():
        stock = counts[ARMS.index("stock")]
        print(f"| {name} | " + " | ".join(f"{c} ({100 * (c - stock) / stock:+.0f}%)" for c in counts) + " |")


if __name__ == "__main__":
    main()
