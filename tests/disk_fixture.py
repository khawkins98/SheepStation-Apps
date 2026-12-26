"""Build private SheepDisk media with a two-byte difference and reversed fork rankings."""
import argparse
import binascii
import json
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


def sample(data_size, resource_size):
    # One unnamed DATA resource. The 50-byte map contains a type list at
    # offset 28, a single reference and an empty name list at the end.
    payload = bytes(resource_size - 256 - 4 - 50)
    block = struct.pack('>I', len(payload)) + payload
    header = struct.pack('>IIII', 256, 256 + len(block), len(block), 50)
    table = header + struct.pack('>8xHHH4sHHhhII', 28, 50, 0, b'DATA', 0, 10, 128, -1, 0, 0)
    resource = header.ljust(256, b'\0') + block + table
    data = bytes(data_size)
    mb = bytearray(128)
    mb[1:8] = b'\x06Sample'
    mb[65:73] = b'BINA????'
    struct.pack_into('>II', mb, 83, len(data), len(resource))
    mb[122:124] = bytes([129, 129])
    struct.pack_into('>H', mb, 124, binascii.crc_hqx(mb[:124], 0))
    return bytes(mb) + data + bytes(-len(data) % 128) + resource + bytes(-len(resource) % 128)


def forks(binary):
    d, r = struct.unpack_from('>II', binary, 83)
    start = 128 + d + (-d % 128)
    return sha(binary[128:128+d]), sha(binary[start:start+r])


def build(app, other):
    with tempfile.TemporaryDirectory() as temp:
        home = Path(temp)

        def h(*args):
            subprocess.run(args, cwd=home, env=dict(os.environ, HOME=temp), check=True)

        volume = home / 'volume'
        volume.write_bytes(bytes(4 * 1024 * 1024))
        h('hformat', '-l', 'Disk Trial', volume)
        try:
            h('hmkdir', ':Applications')
            for name, binary in [('SheepDisk', app), ('Sample', other)]:
                source = home / (name + '.bin')
                source.write_bytes(binary)
                h('hcopy', '-m', source, ':Applications:' + name)
        finally:
            h('humount')
        image = wrap(volume.read_bytes(), 'Disk Trial')
    files = inventory(image[32768:])
    expected = {'Applications:SheepDisk': app, 'Applications:Sample': other}
    if files.keys() != expected.keys():
        raise ValueError('Unexpected trial inventory')
    for path, binary in expected.items():
        meta, hashes = files[path]
        if meta[4:14] != binary[65:74] + binary[101:102] or hashes != forks(binary):
            raise ValueError('Fork or Finder metadata mismatch for ' + path)
    return image


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('suite', type=Path)
    parser.add_argument('output', type=Path)
    parser.add_argument('--pin', required=True)
    args = parser.parse_args()
    subprocess.run([sys.executable, '-B', ROOT / 'tests/suite.py', args.suite,
                    '--pin', args.pin], check=True)
    raw = (args.suite / 'manifest.json').read_bytes()
    app = (args.suite / 'SheepDisk.bin').read_bytes()
    if sha(raw) != args.pin or sha(app) != json.loads(raw)['files']['SheepDisk.bin']:
        raise ValueError('Suite changed after verification')
    data, resource = struct.unpack_from('>II', app, 83)
    if data <= resource + 2 or data < 312:
        raise ValueError('SheepDisk must have a larger data fork')
    image = build(app, sample(resource, data - 2))
    with args.output.open('xb') as output:
        os.fchmod(output.fileno(), 0o400)
        output.write(image)
    print('SheepDisk data and resource bytes', data, resource)
    print('Sample data and resource bytes', resource, data - 2)
    print('SHA-256', sha(image), args.output)


if __name__ == '__main__':
    main()
