"""Private loopback catalog. Keep a generated disc only with an explicit destination."""
from functools import partial
from hashlib import sha256
from http.server import HTTPServer, SimpleHTTPRequestHandler
import json
from pathlib import Path
import struct
import sys
import tempfile
from threading import Thread

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT/'tools'))
from volume_icons import verify as verify_icon
import depot
from catalog import normalize, scan


def reject(fn, *args):
    try:
        fn(*args)
    except ValueError:
        return
    raise AssertionError('Accepted malformed input')


def test(directory):
    vault = ROOT/'build/Vault'
    server = HTTPServer(('127.0.0.1',0),partial(SimpleHTTPRequestHandler, directory=str(vault)))
    worker = Thread(target=server.serve_forever)
    worker.start()
    try:
        rows = []
        for v in (1,2):
            data = (vault/f'Monitor {v}.shp').read_bytes()
            rows.append(dict(app='SheepMonitor',version=v,bytes=len(data),
                             sha256=sha256(data).hexdigest(),
                             url=f'http://127.0.0.1:{server.server_port}/Monitor%20{v}.shp'))
        with tempfile.TemporaryDirectory() as work:
            source = Path(work)/'catalog.json'

            def catalog(items):
                source.write_text(json.dumps(items))
                return source, sha256(source.read_bytes()).hexdigest(), True

            catalog(rows)
            reject(depot.collect, source, '0'*64, True)
            reject(depot.collect, *catalog([dict(rows[0], sha256='0'*64)]))
            reject(depot.collect, *catalog([dict(rows[0], bytes=42_000)]))
            reject(depot.collect, *catalog([dict(rows[0], version=3)]))
            reject(depot.collect, *catalog([rows[0],rows[0]]))
            reject(depot.download, rows[0]['url'], 1, False)
            reject(depot.download, 'http://example.invalid:8000/x', 1, True)
            reject(depot.parcel, data[:-1] + bytes([data[-1]^1]))
            files = depot.collect(*catalog(rows))
    finally:
        server.shutdown()
        server.server_close()
        worker.join()
    disc = depot.publish(files, directory)
    image = disc.read_bytes()
    assert image[33828:33840] == b'\x0bSheep Depot'
    verify_icon(image, 'depot')
    volume = image[32768:]
    listed, words = scan(volume, True)
    assert not words and normalize(volume) == volume
    assert listed.pop((2,b'Icon\r'))[0][4:13] == b'iconMACS\x40'
    assert {name.decode(): hashes[0] for (_,name),(_,hashes) in listed.items()} == {
        name:sha256(data).hexdigest() for name,data in files.items()}
    for off in (1024+20,1024+150,1024+152,1024+84):
        bad = bytearray(volume)
        struct.pack_into('>H',bad,off,65535)
        reject(normalize,bad)
    tree = (struct.unpack_from('>H',volume,1052)[0] + struct.unpack_from('>H',volume,1174)[0])*512
    leaf = tree+512*struct.unpack_from('>I',volume,tree+24)[0]
    for offset in (leaf,leaf+510,tree+32,tree+24):
        bad=bytearray(volume)
        struct.pack_into('>H',bad,offset,65535)
        reject(normalize,bad)
    # Recreate the legacy duplicate word in one fresh file record. Anything
    # other than the exact first extent must fail instead of being "repaired".
    u16 = lambda pos: struct.unpack_from('>H', volume, pos)[0]
    for i in range(u16(leaf+10)):
        key = leaf + u16(leaf+510-i*2)
        rec = key + ((volume[key]+2)&~1)
        if u16(rec) == 512 and u16(rec+74):
            break
    else:
        raise AssertionError('Expected a file with allocated data')
    raw = bytearray(volume)
    struct.pack_into('>H', raw, rec+24, u16(rec+74))
    assert normalize(raw) == volume
    for pos, value in ((rec+24, 65535), (rec+34, 1),
                       (rec+74, u16(1174)), (rec+76, 65535)):
        bad = bytearray(volume)
        struct.pack_into('>H', bad, pos, value)
        reject(normalize, bad)
    cycle = bytearray(volume)
    struct.pack_into('>I', cycle, leaf, (leaf-tree)//512)
    reject(normalize, cycle)
    print('Depot loopback and malformed media tests passed',disc)


if __name__ == '__main__':
    with tempfile.TemporaryDirectory() as tmp:
        test(Path(sys.argv[1]) if len(sys.argv)>1 else Path(tmp))
