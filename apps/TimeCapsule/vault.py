"""Generate two deterministic local SheepMonitor packages and their trusted pins."""
from pathlib import Path
import binascii
import hashlib
import struct
import sys


# The managed updater preserves Installed:Vault, including journals.
# Keep each historical pair in slot order, oldest first.
prior_vault = (
    ('SheepMonitor', 1, 79213, '6c85ec1f8682d152bc008a996deaf88f2b7839e2b48a13016bc985727e7a2b95'),
    ('SheepMonitor', 2, 79213, '861eeb7b52611ee29a570ad22a5dbc831dff7a8ab428589eab436fffe09b9447'),
    ('SheepMonitor', 1, 84326, '1cb9e9f6f3d44a5c676e707c873add82acc7249ced99b38b54eb04286473f048'),
    ('SheepMonitor', 2, 84326, 'c6f2933ef3c5c179796440e7c665ff0f0c1824f600d33e5fb0279d34f8067917'),
)

def archive(source, version, name='SheepMonitor', creator=b'MnL1'):
    # Only the trusted build recipes choose an application identity.
    leaf = name.encode('ascii')
    if not (1 <= len(leaf) <= 22 and name.isalnum() and len(creator) == 4):
        raise ValueError('Invalid application identity')
    app = source.read_bytes()
    if app[65:73] != b'APPL' + creator or binascii.crc_hqx(app[:124], 0) != int.from_bytes(app[124:126], 'big'):
        raise ValueError(f'Unexpected MacBinary identity or CRC in {source}')
    size, length = struct.unpack_from('>II', app, 83)
    offset = 128 + ((size + 127) // 128) * 128
    data = app[128:128+size]
    resource = app[offset:offset+length]
    if not data.startswith(b'Joy!peffpwpc') or len(resource) != length or not length:
        raise ValueError(f'Incomplete application in {source}')

    header = bytearray(96)
    header[:8] = b'SHEEP001'
    header[8:9+len(leaf)] = bytes([len(leaf)]) + leaf
    header[40:48] = app[65:73]
    # Package timestamps use a stable epoch (2000-01-01 on a Mac). Build-time
    # MacBinary dates must not change pins and orphan existing installations.
    flags = 0x2000 if b'BNDL' in resource else 0
    struct.pack_into('>IIIIII', header, 48, flags, 3029529600, 3029529600, size, length, version)
    payload = header + data + resource
    return payload + hashlib.sha256(payload).digest()


def main(build):
    folder = build / 'Vault'
    folder.mkdir(exist_ok=True)
    pins = []
    for version, name in enumerate(('SheepMonitor', 'MonitorUpdate'), 1):
        content = archive(build / (name + '.bin'), version)
        (folder / f'Monitor {version}.shp').write_bytes(content)
        pins.append(' "' + content[-32:].hex() + '"')
    if [v for _, v, _, _ in prior_vault] != [1, 2] * (len(prior_vault)//2):
        raise ValueError('Incomplete or reordered Vault pair')
    earlier = [f' "{digest}"' for _, _, _, digest in prior_vault]
    (build / 'MonitorPins.h').write_text('static const char *pins[]={\n' + ',\n'.join(pins) + '\n};\n'
                                         + 'static const char *priorPins[]={\n' + ',\n'.join(earlier) + '\n};\n')


if __name__ == '__main__':
    main(Path(sys.argv[1]))
