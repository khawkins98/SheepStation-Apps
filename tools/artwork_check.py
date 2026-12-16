"""Compare the BNDL and icon bytes in a MacBinary build with the checked-in Rez."""
from pathlib import Path
import re
import struct
import argparse
from artwork import CATALOG

def resources(path):
    binary=path.read_bytes()
    size, length = struct.unpack_from('>II', binary, 83)
    start=128+((size+127)//128)*128
    fork=binary[start:start+length]
    base,table=struct.unpack_from('>II',fork)
    types=table+struct.unpack_from('>H',fork,table+24)[0]
    count=struct.unpack_from('>H',fork,types)[0]+1
    found={}
    for i in range(count):
        tag,n,offset=struct.unpack_from('>4sHH',fork,types+2+i*8)
        for j in range(n+1):
            ident,flags=struct.unpack_from('>h2xI',fork,types+offset+j*12)
            data=base+(flags & 0xFFFFFF)
            length=struct.unpack_from('>I',fork,data)[0]
            key=(tag,ident)
            if key in found or data+4+length>len(fork):
                raise ValueError(f'Bad resource entry {key}')
            found[key]=fork[data+4:data+4+length]
    return found

def registration(app, found):
    creator, entries = CATALOG[app]
    bundle = found[b'BNDL',128]
    if bundle[:8] != creator.encode()+bytes.fromhex('00000001'):
        raise ValueError(f'Wrong creator or group count for {app}')
    offset = 8
    groups = {}
    for _ in range(2):
        tag, last = struct.unpack_from('>4sH', bundle, offset)
        offset += 6
        groups[tag] = [struct.unpack_from('>HH',bundle,offset+4*i) for i in range(last+1)]
        offset += (last+1)*4
    expected = [(i,128+i) for i in range(len(entries))]
    if offset!=len(bundle) or groups!={b'FREF':expected,b'ICN#':expected}:
        raise ValueError(f'Wrong Finder mappings for {app}')
    for i,(doctype,_) in enumerate(entries):
        if found[b'FREF',128+i] != struct.pack('>4sHB',doctype.encode(),i,0):
            raise ValueError(f'Wrong document type for {app}')
        for tag,n in [(b'icl',32),(b'ics',16)]:
            mono = found[b'ICN#' if n==32 else b'ics#',128+i]
            mask = mono[n*n//8:]
            if (len(mono)!=n*n//4 or not any(mask) or all(v==255 for v in mask)
                    or any(v & ~m for v,m in zip(mono,mask))
                    or len(found[tag+b'4',128+i])!=n*n//2
                    or len(found[tag+b'8',128+i])!=n*n):
                raise ValueError(f'Invalid {n} pixel icon in {app}')


def check(app,path):
    source=(Path(__file__).resolve().parents[1]/'apps'/app/'Icons.r').read_text()
    found=resources(path)
    registration(app,found)
    items=re.findall(r"data '(....)' \((\d+), purgeable\) \{([^}]+)\};",source)
    if len(items)!=2+7*len(CATALOG[app][1]):
        raise ValueError('Incomplete resource list')
    for tag,num,block in items:
        expected=bytes.fromhex(''.join(re.findall(r'"([A-F0-9]+)"',block)))
        if not expected or found.get((tag.encode(),int(num)))!=expected:
            raise ValueError(f'{path} missing or changed {tag} {num}')
    print(f'{path} verified {len(items)} Finder resources')

if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('app',choices=CATALOG)
    parser.add_argument('file',type=Path)
    args=parser.parse_args()
    check(args.app,args.file)
