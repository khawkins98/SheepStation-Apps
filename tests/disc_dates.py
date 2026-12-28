"""Audit CueSheet media byte differences without editing either image."""
from collections import Counter
from catalog import date_fields


def compare_disc(first, second):
    if len(first) != len(second):
        raise ValueError('CueSheet.dsk size changed')
    start = 64 * 512  # Driver descriptor and partition map from disc.wrap.
    fields = date_fields(memoryview(first)[start:])
    if fields != date_fields(memoryview(second)[start:]):
        raise ValueError('HFS date field layout changed')
    copy = bytearray(second)
    counts = Counter()
    for offset, kind in fields.items():
        for pos in range(start+offset, start+offset+8):
            if first[pos] != copy[pos]:
                counts[kind] += 1
                copy[pos] = first[pos]
    if first != copy:
        pos = next(i for i, (a, b) in enumerate(zip(first, copy)) if a != b)
        raise ValueError(f'CueSheet.dsk difference outside HFS dates at byte {pos}')
    return counts
