"""Build private SheepDisk media with a two-byte difference and reversed fork rankings."""
import argparse
import binascii
import json
import os
from pathlib import Path
import struct
import subprocess
import sys
from trial_image import ROOT, build_trial, sha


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


def build(app, other):
    return build_trial('Disk Trial', {'SheepDisk': app, 'Sample': other})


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
