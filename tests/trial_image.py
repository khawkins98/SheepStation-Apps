"""Build a read-only trial disc payload from prepared MacBinary files."""
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
from catalog import inventory
from disc import wrap
from verify import sha


def forks(binary):
    d, r = struct.unpack_from('>II', binary, 83)
    start = 128 + d + (-d % 128)
    return sha(binary[128:128+d]), sha(binary[start:start+r])


def build_trial(label, files, raw=None):
    """Put MacBinary and optional raw data files under Applications on a new disc."""
    raw = raw or {}
    folders = {}
    if files.keys() & raw.keys():
        raise ValueError('Duplicate trial file')
    for path in (*files, *raw):
        parts = path.split(':')
        if any(not 1 <= len(part.encode('mac_roman')) <= 31 for part in parts):
            raise ValueError('Invalid trial path')
        for end in range(1, len(parts)):
            folders[':'.join(parts[:end])] = None
    with tempfile.TemporaryDirectory() as temp:
        home = Path(temp)

        def h(*args):
            subprocess.run(args, cwd=home, env=dict(os.environ, HOME=temp), check=True)

        volume = home / 'volume'
        volume.write_bytes(bytes(4 * 1024 * 1024))
        h('hformat', '-l', label, volume)
        try:
            h('hmkdir', ':Applications')
            for folder in folders:
                h('hmkdir', ':Applications:' + folder)
            for mode, inputs in [('-m', files), ('-r', raw)]:
                source = home / ('input.bin' if mode == '-m' else 'input.txt')
                for name, data in inputs.items():
                    source.write_bytes(data)
                    h('hcopy', mode, source, ':Applications:' + name)
        finally:
            h('humount')
        image = wrap(volume.read_bytes(), label)
    actual = inventory(image[32768:])
    if actual.keys() != {'Applications:' + name for name in (*files, *raw)}:
        raise ValueError('Unexpected trial inventory')
    for name, binary in files.items():
        meta, hashes = actual['Applications:' + name]
        if meta[4:14] != binary[65:74] + binary[101:102] or hashes != forks(binary):
            raise ValueError('Fork or Finder metadata mismatch for ' + name)
    for name, data in raw.items():
        if actual['Applications:' + name][1] != (sha(data), sha(b'')):
            raise ValueError('Data mismatch for ' + name)
    return image
