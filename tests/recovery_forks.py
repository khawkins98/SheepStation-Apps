"""Compare a stopped guest's collision and recovery results with a pinned suite."""
import argparse
from hashlib import sha256
import json
from pathlib import Path
import struct
import sys

from guest_forks import read

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from catalog import inventory


def digest(data):
    return sha256(data).hexdigest()


def package_files(package, version):
    """Derive application forks and the exact Install.h receipt from the package."""
    head, payload, trailer = package[:96], package[96:-32], package[-32:]
    if len(package) < 128 or digest(package[:-32]) != trailer.hex():
        raise ValueError('Damaged practice package')
    d, r, release = struct.unpack_from('>III', head, 60)
    if (head[:8] != b'SHEEP001' or head[8:21] != b'\x0cSheepMonitor'
            or release != version or d+r != len(payload) or not d or not r):
        raise ValueError('Unexpected practice release')
    receipt = (f'SheepPkg 1\rApplication SheepMonitor\rVersion {version}\r'
               f'SHA256 {trailer.hex()}\rHeader {head.hex()}\r').encode('ascii')
    return {
        'SheepMonitor': (head[40:48] + head[50:52], (digest(payload[:d]), digest(payload[d:]))),
        'SheepPkg Receipt': (b'TEXTttxt\0\0', (digest(receipt), digest(b''))),
    }


def references(suite, pin, vault):
    manifest = (suite / 'manifest.json').read_bytes()
    image = (suite / 'Suite.dsk').read_bytes()
    if digest(manifest) != pin or digest(image) != json.loads(manifest)['files']['Suite.dsk']:
        raise ValueError('Suite does not match the trusted manifest')
    files = inventory(image[32768:])
    expected = {}
    for leaf in ('Cues/Bell.wav', 'Player/CueSheet'):
        meta, hashes = files['Applications:' + leaf.replace('/', ':')]
        expected[leaf] = (meta[4:14], hashes)
    expected['Cues/CueSheet'] = expected['Player/CueSheet']
    for version in (1, 2):
        leaf = f'Monitor {version}.shp'
        package = (vault / leaf).read_bytes()
        if digest(package) != files['Applications:Vault:' + leaf][1][0]:
            raise ValueError('Mismatched build for ' + leaf)
        for name, identity in package_files(package, version).items():
            expected[f'Vault/Entry {version:03d}/{name}'] = identity
    return {'/Desktop Folder/Applications/' + path: value for path, value in expected.items()}


def compare(expected, actual):
    for path, (info, hashes) in expected.items():
        item = actual[path]
        if tuple(item[key]['sha256'] for key in ('dataFork', 'resourceFork')) != hashes:
            raise ValueError('Fork mismatch for ' + path)
        # Finder may set kHasBeenInited while arranging icons.
        if ((item['type'] + item['creator']).encode('mac_roman') != info[:8] or
                (int(item['flags'], 16) ^ int.from_bytes(info[8:], 'big')) & ~0x0100):
            raise ValueError('Finder metadata mismatch for ' + path)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('suite', type=Path)
    parser.add_argument('vault', type=Path)
    parser.add_argument('disk', type=Path)
    parser.add_argument('--pin', required=True)
    args = parser.parse_args()
    expected = references(args.suite, args.pin, args.vault)
    results = read(args.disk, list(expected))
    compare(expected, results)
    print(json.dumps(results, indent=2))
