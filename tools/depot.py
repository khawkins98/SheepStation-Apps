"""Fetch a host-approved, SHA-256 pinned catalog into a read-only Sheep Depot disc."""
import argparse
import hashlib
import http.client
import json
import os
from pathlib import Path
import re
import struct
import subprocess
import tempfile
from urllib.parse import urlsplit

from disc import wrap
from volume_icon import install as install_icon

LIMIT = 4*1024*1024 + 128


def require(condition, reason):
    if not condition:
        raise ValueError(reason)


def parcel(data):
    require(128 < len(data) <= LIMIT and data[:8] == b'SHEEP001' and data[40:44] == b'APPL',
            'Expected an application parcel')
    n = data[8]
    d, r, version = struct.unpack_from('>III', data, 60)
    require(1 <= n <= 22 and re.fullmatch(rb'[A-Za-z0-9 -]+', data[9:9+n]) and
            data[9:9+n].strip() == data[9:9+n] and d and r and version and
            d+r+128 == len(data) and data[96:108] == b'Joy!peffpwpc' and
            hashlib.sha256(data[:-32]).digest() == data[-32:], 'Invalid package or forks')
    return data[9:9+n].decode('ascii'), version


def download(url, size, local):
    require(isinstance(url, str) and url.isascii() and len(url) <= 1024 and
            all(32 < ord(c) < 127 for c in url) and not any(c in url for c in '@#?\\'),
            'Expected a direct URL without credentials, fragment or query')
    u = urlsplit(url)
    require(u.hostname and u.path.startswith('/'), 'Missing host or resource')
    if local:
        require(u.scheme == 'http' and u.hostname == '127.0.0.1' and u.port,
                'Test mode only accepts literal IPv4 loopback')
        connection = http.client.HTTPConnection(u.hostname, u.port, timeout=15)
    else:
        require(u.scheme == 'https' and u.port in (None, 443), 'HTTPS on port 443 required')
        connection = http.client.HTTPSConnection(u.hostname, timeout=15)
    try:
        # A request goes only to the operator-supplied origin. No redirects, cookies,
        # proxy credentials, archive expansion or guest-supplied network input.
        connection.request('GET', u.path)
        with connection.getresponse() as response:
            require(response.status == 200 and not response.getheader('Content-Encoding')
                    and response.getheader('Content-Length') == str(size)
                    and not response.getheader('Transfer-Encoding'), 'Unexpected response or size')
            data = response.read(size+1)
            require(len(data) == size, 'Incomplete response')
            return data
    finally:
        connection.close()


def collect(source, pin, local):
    with source.open('rb') as f:
        raw = f.read(65537)
    require(len(raw) <= 65536 and hashlib.sha256(raw).hexdigest() == pin, 'Catalog pin mismatch')
    rows = json.loads(raw)
    require(isinstance(rows, list) and 1 <= len(rows) <= 32, 'Expected 1 to 32 packages')
    files, lines, releases = {}, [], set()
    total = 0
    for i, row in enumerate(rows, 1):
        require(isinstance(row, dict) and set(row) == {'url','bytes','sha256','app','version'},
                'Invalid catalog entry')
        size, digest = row['bytes'], row['sha256']
        require(type(size) is int and 128 < size <= LIMIT and type(row['version']) is int
                and isinstance(digest, str) and re.fullmatch('[a-f0-9]{64}', digest), 'Invalid pin')
        total += size
        require(total <= 14*1024*1024, 'Catalog exceeds disc budget')
        data = download(row['url'], size, local)
        require(hashlib.sha256(data).hexdigest() == digest, 'Download digest mismatch')
        app, version = parcel(data)
        require((app, version) == (row['app'], row['version']) and
                (app.lower(), version) not in releases, 'Unexpected or duplicate release')
        releases.add((app.lower(), version))
        name = f'{app[:15]} {version}.shp'
        require(name.lower() not in {f.lower() for f in files}, 'Ambiguous package filename')
        files[name] = data
        lines.append(f'{name}\t{size}\t{digest}\tdepot:package\r')
    files['Fetch List'] = ''.join(lines).encode('ascii')
    return files


def publish(files, destination):
    destination.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=destination) as folder:
        home = Path(folder).resolve()
        disk = home/'disc'
        with disk.open('xb') as f:
            f.truncate(16*1024*1024)

        def h(*args):
            subprocess.run(args, cwd=home, env=dict(os.environ, HOME=str(home)), check=True)

        h('hformat', '-l', 'Sheep Depot', disk)
        try:
            install_icon(h, home, 'depot')
            for name, data in files.items():
                source = home/'input'
                source.write_bytes(data)
                h('hcopy', '-r', source, ':'+name)
                h('hcopy', '-r', ':'+name, home/'check')
                require((home/'check').read_bytes() == data, 'HFS round trip failed')
                (home/'check').unlink()
        finally:
            h('humount')
        image = wrap(disk.read_bytes(), 'Sheep Depot')
        disk.write_bytes(image)
        target = destination/f'Sheep Depot-{hashlib.sha256(image).hexdigest()}.dsk'
        os.link(disk, target)
        return target


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('catalog', type=Path)
    parser.add_argument('--pin', required=True)
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--test-loopback', action='store_true')
    args = parser.parse_args()
    print(publish(collect(args.catalog, args.pin, args.test_loopback), args.output))
