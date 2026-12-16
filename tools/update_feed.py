"""Refresh a Sheep Updates disc from a maintainer-pinned HTTPS catalog."""
import argparse
from hashlib import sha256
import http.client
import json
import os
from pathlib import Path
import re
import ssl
import struct
import subprocess
import sys
import tempfile
from urllib.parse import quote, urlsplit

from depot import LIMIT, parcel, require
from macbinary import prepare

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from updates import media
from updates.catalog import releases

HEX = re.compile('[0-9a-f]{64}')
CATALOG_LIMIT = 65536


def endpoint(url):
    # Only the operator chooses an origin and directory. No URL joining or
    # decoding of server input, including encoded separators and dot segments.
    require(len(url) <= 1024 and re.fullmatch(
        r'https://[A-Za-z0-9.-]+(?::[0-9]{1,5})?(?:/[A-Za-z0-9_-]+)*/catalog\.json', url),
        'Expected a direct HTTPS catalog.json URL')
    u = urlsplit(url)
    require(u.port != 0 and all(re.fullmatch(r'[A-Za-z0-9](?:[A-Za-z0-9-]{0,61}[A-Za-z0-9])?', label)
                                for label in u.hostname.split('.')), 'Invalid host or port')
    return u


def fetch(origin, context, leaf, size=None):
    connection = http.client.HTTPSConnection(origin.hostname, origin.port, timeout=15, context=context)
    try:
        connection.request('GET', origin.path.rsplit('/', 1)[0] + '/' + quote(leaf, safe=''))
        with connection.getresponse() as response:
            length = response.getheader('Content-Length', '')
            require(response.status == 200 and 'Transfer-Encoding' not in response.headers
                    and 'Content-Encoding' not in response.headers
                    and re.fullmatch('[1-9][0-9]{0,6}', length)
                    and (int(length) <= CATALOG_LIMIT if size is None else int(length) == size),
                    f'Unexpected HTTPS response or length for {leaf}')
            data = response.read(int(length))
            require(len(data) == int(length), f'Truncated {leaf}')
            return data
    finally:
        connection.close()


def unique(pairs):
    result = dict(pairs)
    require(len(result) == len(pairs), 'Duplicate catalog field')
    return result


def compatible(raw, binary):
    prepare(binary, 'SheepPkg')
    d, r = struct.unpack_from('>II', binary, 83)
    require(binary[69:73] == b'ShP1' and d and r and
            128 + (d+127)//128*128 + r <= len(binary), 'Invalid SheepPkg forks')
    # The current PowerPC build stores its release pins as C strings.
    # Inspect only executable data, never the resource fork or padding.
    code = binary[128:128+d]
    pins = re.findall(rb'([0-9a-f]{64})\0', code)
    rows = json.loads(raw.decode('utf-8'), object_pairs_hook=unique)
    require(isinstance(rows, list) and len(rows) == len(releases), 'Incomplete release set')
    total = 0
    for row, (leaf, name, _, version, summary, notes) in zip(rows, releases):
        expected = dict(file=leaf, name=name, version=version, summary=summary, notes=notes)
        require(isinstance(row, dict) and set(row) == expected.keys() | {'bytes', 'sha256', 'digest'}
                and type(row['version']) is int and all(row[k] == v for k, v in expected.items())
                and type(row['bytes']) is int and 128 < row['bytes'] <= LIMIT
                and all(isinstance(row[k], str) and HEX.fullmatch(row[k]) for k in ('sha256', 'digest')),
                f'Invalid release for {leaf}')
        total += row['bytes']
    require(total <= 6*1024*1024, 'Packages exceed disc budget')
    require(sorted(pins) == sorted(row['digest'].encode() for row in rows)
            and len(set(pins)) == len(rows), 'Catalog incompatible with compiled pins')
    return rows


def refresh(url, pin, updater, output, ca=None, *, advanced=None):
    origin = endpoint(url)
    require(HEX.fullmatch(pin), 'Expected a lowercase catalog SHA-256 pin')
    context = ssl.create_default_context(cafile=ca)
    raw = fetch(origin, context, 'catalog.json')
    require(sha256(raw).hexdigest() == pin, 'Catalog pin mismatch')
    with updater.open('rb') as source:
        binary = source.read(1024*1024 + 1)
    require(len(binary) <= 1024*1024, 'Updater too large')
    prepare(binary, 'Sheep Update')
    require(binary[69:73] == b'SUd1', 'Expected Sheep Update launcher')
    manager = advanced if advanced is not None else updater.with_name('SheepPkg.bin')
    with manager.open('rb') as source:
        utility = source.read(1024*1024 + 1)
    require(len(utility) <= 1024*1024, 'SheepPkg too large')
    require(utility[65:73] == b'APPLShP1', 'Expected local SheepPkg')
    rows = compatible(raw, utility)
    output.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=output) as tmp:
        base = Path(tmp).resolve()
        (base/'SheepUpdate.bin').write_bytes(binary)
        (base/'SheepPkg.bin').write_bytes(utility)
        packages = base/'updates'
        packages.mkdir()
        (packages/'catalog.json').write_bytes(raw)
        for row, (leaf, name, creator, version, _, _) in zip(rows, releases):
            data = fetch(origin, context, leaf, row['bytes'])
            require(sha256(data).hexdigest() == row['sha256']
                    and parcel(data) == (name, version) and data[44:48] == creator
                    and data[-32:].hex() == row['digest'], f'Package mismatch for {leaf}')
            (packages/leaf).write_bytes(data)
        media.build(base, seed=False)
        disk = base/'Sheep Updates.dsk'
        target = output/f'Sheep Updates-{pin}.dsk'
        # Same filesystem, atomic create even if another refresh wins the race.
        os.link(disk, target)
        return target


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('url')
    parser.add_argument('--pin', required=True)
    parser.add_argument('--updater', required=True, type=Path)
    parser.add_argument('--manager', '--advanced', dest='advanced', type=Path, help='Trusted SheepPkg.bin beside the launcher by default')
    parser.add_argument('--output', required=True, type=Path)
    parser.add_argument('--ca', type=Path, help='Trusted CA bundle for a private HTTPS server')
    args = parser.parse_args()
    try:
        print(refresh(args.url, args.pin, args.updater, args.output, args.ca, advanced=args.advanced))
    except (ValueError, OSError, http.client.HTTPException, subprocess.CalledProcessError,
            RecursionError) as error:
        parser.exit(1, f'Refresh failed: {error}\n')
