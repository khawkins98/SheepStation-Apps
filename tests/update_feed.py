"""Exercise the host refresher over real TLS, without a public endpoint or a guest."""
from hashlib import sha256
from http.server import BaseHTTPRequestHandler, HTTPServer
import json
from pathlib import Path
import shutil
import ssl
import struct
import subprocess
import sys
import tempfile
from threading import Thread
import unittest
from urllib.parse import quote

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT/'tools'))
from volume_icons import verify as verify_icon
from catalog import inventory
from update_feed import endpoint, refresh


def digest(data):
    return sha256(data).hexdigest()


class Handler(BaseHTTPRequestHandler):
    def log_message(self, *args):
        pass

    def do_GET(self):
        self.server.requests.append(self.path)
        status, body, length = self.server.routes.get(self.path, (404, b'', 0))
        self.send_response(status)
        if status == 302:
            self.send_header('Location', '/escape')
        self.send_header('Content-Length', str(length))
        self.end_headers()
        self.wfile.write(body)


class Feed(unittest.TestCase):
    def test_paths(self):
        for url in ('http://a/catalog.json', 'https://a@b/catalog.json',
                    'https://a/../catalog.json', 'https://a/%2f/catalog.json',
                    'https://a//catalog.json', 'https://a/catalog.json?next=b'):
            with self.assertRaises(ValueError):
                endpoint(url)

    def test_delivery(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        home = Path(tmp.name)
        updater = home/'SheepUpdate.bin'
        shutil.copyfile(build/updater.name, updater)
        manager = home/'SheepPkg.bin'
        shutil.copyfile(build/manager.name, manager)
        folder = home/'updates'
        folder.mkdir()
        for source in [build/'updates/catalog.json', *(build/'updates').glob('*.shp')]:
            shutil.copyfile(source, folder/source.name)

        cert, key = home/'cert.pem', home/'key.pem'
        subprocess.run(['openssl', 'req', '-x509', '-newkey', 'rsa:2048', '-nodes',
                        '-keyout', key, '-out', cert, '-days', '1', '-subj', '/CN=localhost',
                        '-addext', 'subjectAltName=IP:127.0.0.1'], check=True, capture_output=True)
        tls = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
        tls.load_cert_chain(cert, key)
        server = HTTPServer(('127.0.0.1', 0), Handler)
        self.addCleanup(server.server_close)
        server.socket = tls.wrap_socket(server.socket, server_side=True)
        server.requests = []
        server.routes = {}
        for file in folder.iterdir():
            data = file.read_bytes()
            server.routes['/trial/'+quote(file.name)] = (200, data, len(data))
        thread = Thread(target=server.serve_forever)
        thread.start()
        self.addCleanup(thread.join)
        self.addCleanup(server.shutdown)

        url = f'https://127.0.0.1:{server.server_port}/trial/catalog.json'
        output = home/'delivery'
        catalog = '/trial/catalog.json'
        raw = (folder/'catalog.json').read_bytes()
        pin = digest(raw)
        with self.assertRaises(ssl.SSLCertVerificationError):
            refresh(url, pin, updater, output)
        target = refresh(url, pin, updater, output, cert)
        rows = json.loads(raw)
        self.assertEqual(server.requests, [catalog]+['/trial/'+quote(r['file']) for r in rows])
        image = target.read_bytes()
        self.assertEqual(image[:2], b'ER')
        files = verify_icon(image, 'updates')
        self.assertEqual(files.pop('Icon\r')[0][4:13], b'iconMACS\x40')
        meta, hashes = files.pop('Sheep Updates:Sheep Update')
        self.assertEqual(meta[4:12], b'APPLSUd1')
        binary = updater.read_bytes()
        d, r = struct.unpack_from('>II', binary, 83)
        offset = 128 + (d+127)//128*128
        self.assertEqual(hashes, (digest(binary[128:128+d]), digest(binary[offset:offset+r])))
        for row in rows:
            _, hashes = files.pop('Sheep Updates:Packages:'+row['file'])
            self.assertEqual(hashes, (row['sha256'], digest(b'')))
        pins = json.loads((Path(__file__).resolve().parents[1]/'updates/previews.json').read_text())
        self.assertEqual(set(pins), {r['name'] for r in rows})
        for name, preview_pin in pins.items():
            self.assertEqual(files.pop('Sheep Updates:Previews:'+name)[1], (preview_pin, digest(b'')))
        for row in rows[:2]:
            self.assertEqual(files.pop('Sheep Updates:Installed:Vault:'+row['file'])[1][0], row['sha256'])
        for name in ('Bell', 'Crossfade', 'Curtain'):
            self.assertEqual(files.pop('Sheep Updates:Installed:Cues:'+name+'.wav')[0][4:8], b'WAVE')
        files.pop('Sheep Updates:Installed:SDK License')
        self.assertEqual(set(files), {'Sheep Updates:SheepPkg'})
        with self.assertRaisesRegex(ValueError, 'Expected local SheepPkg'):
            refresh(url, pin, updater, home/'wrong', cert, advanced=updater)
        utility = build/'SheepPkg.bin'
        server.requests.clear()
        extra = refresh(url, pin, updater, home/'advanced', cert, advanced=utility)
        self.assertEqual(server.requests, [catalog]+['/trial/'+quote(r['file']) for r in rows])
        bundled = inventory(extra.read_bytes()[32768:])
        bundled.pop('Icon\r')
        meta, hashes = bundled.pop('Sheep Updates:SheepPkg')
        self.assertEqual(meta[4:12], b'APPLShP1')
        pkg = utility.read_bytes()
        d, r = struct.unpack_from('>II', pkg, 83)
        offset = 128 + (d+127)//128*128
        self.assertEqual(hashes, (digest(pkg[128:128+d]), digest(pkg[offset:offset+r])))
        self.assertEqual(set(bundled), set(inventory(image[32768:]))-set(files)-{'Icon\r'})
        with self.assertRaises(FileExistsError):
            refresh(url, pin, updater, output, cert)

        def reject(expected, requests, trust=pin):
            server.requests.clear()
            with self.assertRaisesRegex(ValueError, expected):
                refresh(url, trust, updater, output, cert)
            self.assertEqual(server.requests, requests)
            self.assertEqual(list(output.iterdir()), [target])
            self.assertEqual(target.read_bytes(), image)

        reject('pin mismatch', [catalog], '0'*64)
        server.routes[catalog] = (200, raw+b' ', len(raw)+1)
        reject('pin mismatch', [catalog])
        server.routes[catalog] = (302, b'', 0)
        reject('response', [catalog])
        server.routes[catalog] = (200, b'', 65537)
        reject('response', [catalog])
        for field, value in [('file', '../evil.shp'), ('file', 'https://other/x'),
                             ('version', True), ('bytes', 99999999), ('name', 'SheepEdit')]:
            changed = json.loads(raw)
            changed[0][field] = value
            body = json.dumps(changed).encode()
            server.routes[catalog] = (200, body, len(body))
            reject('Invalid release', [catalog], digest(body))

        server.routes[catalog] = (200, raw, len(raw))
        manager.write_bytes(pkg.replace(rows[0]['digest'].encode(), b'0'*64))
        reject('compiled pins', [catalog])
        manager.write_bytes(pkg)
        first = '/trial/Monitor%201.shp'
        data = (folder/'Monitor 1.shp').read_bytes()
        server.routes[first] = (302, b'', 0)
        reject('response', [catalog, first])
        server.routes[first] = (200, b'', len(data)-1)
        reject('response', [catalog, first])
        damaged = bytearray(data)
        damaged[128] ^= 1
        server.routes[first] = (200, damaged, len(data))
        reject('Package mismatch', [catalog, first])
        # Even a new catalog pin and a consistent parcel checksum cannot
        # authorize a fork change absent from the trusted updater.
        damaged[-32:] = sha256(damaged[:-32]).digest()
        rows[0].update(sha256=digest(damaged), digest=damaged[-32:].hex())
        body = json.dumps(rows).encode()
        server.routes[catalog] = (200, body, len(body))
        reject('compiled pins', [catalog], digest(body))


if __name__ == '__main__':
    build = Path(sys.argv.pop(1)) if len(sys.argv) > 1 else ROOT/'build/update-trial'
    unittest.main()
