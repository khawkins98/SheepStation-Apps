"""Check indexed grays and masks without requiring an Assets checkout."""
from hashlib import sha256
from pathlib import Path
import struct
import sys
import tempfile
import zlib

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from artwork import raster


def chunk(tag, data):
    return struct.pack('>I', len(data)) + tag + data + struct.pack('>I', zlib.crc32(tag+data))


def check():
    palette = {'.': ('000', 0, 0), 'X': ('000', 15, 1), 'w': ('555', 0, 0)}
    values = [238, 221, 187, 170, 136, 119, 85, 68, 34, 17]
    for i, v in enumerate(values):
        palette[str(i)] = (f'gray-{v//17:x}', 13, 0)
    # First three pixels distinguish transparent, black and white.
    row = [bytes(4), bytes.fromhex('000000ff'), bytes([255])*4]
    row += [bytes([v,v,v,255]) for v in values]
    width = len(row)*32
    raw = (b'\0'+b''.join(px*32 for px in row))*width
    header = struct.pack('>2I5B',width,width,8,6,0,0,0)
    png = (bytes.fromhex('89504e470d0a1a0a')+chunk(b'IHDR',header)
           +chunk(b'IDAT',zlib.compress(raw))+chunk(b'IEND',b''))
    with tempfile.TemporaryDirectory() as tmp:
        path = Path(tmp)/'ramp.png'
        path.write_bytes(png)
        args = path,sha256(png).hexdigest(),len(row)
        mono,mask,low,high = raster(*args,palette)
        assert tuple(high)==(0,255,0,*range(245,255))*len(row)
        assert tuple(mask[:3])==(0,1,1) and tuple(mono[:3])==(0,1,0)
        assert tuple(low[:3])==(0,15,0)
        for bad in ('gray-0','gray-f','gray-11','gray-c','gray-e'):
            try:
                raster(*args,dict(palette,invalid=(bad,0,0)))
            except ValueError:
                continue
            raise AssertionError(bad)


if __name__=='__main__':
    check()
    print('PASS: grayscale indices, black and white, masks and invalid palette')
