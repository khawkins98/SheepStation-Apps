"""Verify the candidate against a trusted manifest. Supply its digest for external use."""
import argparse
import binascii
import hashlib
import json
from pathlib import Path

CLIPS = ('Bell.wav', 'Crossfade.wav', 'Curtain.wav')
FILES = ['CueSheet.bin', 'CueSheet.dsk', *('Cues/'+name for name in CLIPS)]

def sha(data):
    return hashlib.sha256(data).hexdigest()

def inspect_app(data, name="CueSheet", creator=b"CuSh"):
    label = name.encode("mac_roman")
    if (len(data) < 128 or data[1] != len(label) or data[2:2+len(label)] != label
            or data[65:73] != b'APPL'+creator
            or data[128:140] != b'Joy!peffpwpc'
            or binascii.crc_hqx(data[:124], 0) != int.from_bytes(data[124:126], 'big')):
        raise ValueError(f'invalid {name} PowerPC MacBinary')
    d, r = (int.from_bytes(data[i:i+4], 'big') for i in [83, 87])
    offset = 128 + ((d+127)//128)*128
    if not d or not r or len(data) < offset+r:
        raise ValueError('incomplete forks')
    return dict(type='APPL', creator=creator.decode('ascii'), flags=[data[73],data[101]],
                data=sha(data[128:128+d]), resource=sha(data[offset:offset+r]))

def verify(root, pin=None):
    raw = (root/'manifest.json').read_bytes()
    if pin is not None and sha(raw) != pin:
        raise ValueError('manifest pin mismatch')
    m = json.loads(raw)
    if set(m['files']) != set(FILES):
        raise ValueError('unexpected package inventory')
    for name in FILES:
        if sha((root/name).read_bytes()) != m['files'][name]:
            raise ValueError('checksum mismatch for '+name)
    if inspect_app((root/'CueSheet.bin').read_bytes()) != m['application']:
        raise ValueError('fork mismatch')
    return sha(raw)

if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('directory',type=Path)
    parser.add_argument('--pin')
    args=parser.parse_args()
    print('Verified manifest',verify(args.directory,args.pin))
