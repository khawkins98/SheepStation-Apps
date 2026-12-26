"""Read selected file identities from a private stopped HFS+ guest without mounting."""
import argparse
import fcntl
import hashlib
import json
import os
from pathlib import Path
import subprocess


def inspect(endpoint, path, disk):
    matches = [item for item in endpoint['_catalogRawInventory']
               if item['type'] == 'file' and item['path'] == path]
    if len(matches) != 1:
        raise ValueError(f'Expected one file at {path}')
    item = matches[0]
    raw = item['recordSpan'].raw
    key = disk.be16(raw, 0)
    # HFSPlusCatalogFile.userInfo follows the key, record fields and BSDInfo.
    start = 2 + key + (key & 1) + 48
    result = {'type': raw[start:start+4].decode('mac_roman'),
              'creator': raw[start+4:start+8].decode('mac_roman'),
              'flags': raw[start+8:start+10].hex()}
    for name in ('dataFork', 'resourceFork'):
        fact = item[name]
        if (fact['extentCoverage'] != 'full'
                or fact['primaryExtentBlocks'] != fact['totalBlocks']):
            raise ValueError(f'Incomplete primary extents for {path} {name}')
        fork = disk.Fork(fact['size'], fact['totalBlocks'],
                         [disk.Extent(a, b) for a, b in fact['extents']])
        data = endpoint['_volume'].read_fork(fork, name) if fact['size'] else b''
        if len(data) != fact['size']:
            raise ValueError(f'Short read for {path} {name}')
        result[name] = {'bytes': len(data), 'sha256': hashlib.sha256(data).hexdigest()}
    return result


def read(image, paths):
    import ns_hfs_disk_receipt as disk
    import ns_hfs_vm_off_delta as raw

    image = image.resolve(strict=True)
    if not image.is_file() or image.stat().st_uid != os.getuid():
        raise ValueError('Expected an owned regular file')
    status = subprocess.run(['lsof', '-t', image], capture_output=True, timeout=15)
    if status.returncode != 1 or status.stdout or status.stderr:
        raise ValueError('Image open or availability unknown')
    endpoint = raw.produce_raw_endpoint(image)
    reader = endpoint['_reader']
    try:
        if not endpoint['cleanUnmounted'] or fcntl.fcntl(reader.fd, fcntl.F_GETFL) & os.O_ACCMODE:
            raise ValueError('Expected a clean shutdown and read-only access')
        results = {path: inspect(endpoint, path, disk) for path in paths}
        if reader.identity() != endpoint['identity']:
            raise ValueError('Image changed during inspection')
        return results
    finally:
        reader.close()


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('image', type=Path)
    parser.add_argument('paths', nargs='+')
    args = parser.parse_args()
    print(json.dumps(read(args.image, args.paths), indent=2))
