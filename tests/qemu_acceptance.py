"""Read-only checks on a stopped, disposable QEMU Mac OS 9.2.2 guest."""
import argparse
import hashlib
import json
from pathlib import Path
import struct
import ns_hfs_disk_receipt as hfs

DESKTOP = '/Desktop Folder/'
INSTALLED = DESKTOP + 'Sheep Updates/Installed/'


def require(condition, message):
    if not condition:
        raise ValueError(message)


def verify_disk(image, catalog, workflows, network, upgrade_from=None):
    reader = hfs.Reader(image)
    try:
        volume = hfs.select_volume(reader, hfs.parse_apm(reader))[1]
        files = {f['path']: f for f in volume.catalog_inventory() if f['type'] == 'file'}

        def fork(name, key='dataFork'):
            require(name in files, 'missing file ' + name)
            record = files[name][key]
            require(record['extentCoverage'] == 'full', name + ' incomplete extents')
            extents = [hfs.Extent(a, b) for a, b in record['extents']]
            return volume.read_fork(hfs.Fork(record['size'], record['totalBlocks'], extents), name)

        def offers(source):
            rows = [r for r in json.loads(source.read_text())
                    if (r['name'], r['version']) not in {('SheepMonitor', 1), ('SheepMonitor', 2)}]
            require(len(rows) == len({row['name'] for row in rows}) == 14, 'expected 14 offers')
            return {row['name']: row for row in rows}

        def verify_release(source, row, suffix=''):
            name = row['name']
            blob = (source.parent / row['file']).read_bytes()
            data, resource, version = struct.unpack_from('>III', blob, 60)
            require(version == row['version'] and len(blob) == 128 + data + resource, name)
            digest = hashlib.sha256(blob[:-32]).digest()
            require(digest == blob[-32:] and digest.hex() == row['digest'], name + ' digest')
            root = INSTALLED + name + suffix + '/'
            require(fork(root + name) == blob[96:96 + data], name + ' data fork')
            require(fork(root + name, 'resourceFork') == blob[96 + data:-32], name + ' resource fork')
            expected = (f'SheepPkg 1\rApplication {name}\rVersion {version}\r'
                        f'SHA256 {digest.hex()}\rHeader {blob[:96].hex()}\r').encode()
            require(fork(root + 'SheepPkg Receipt') == expected, name + ' receipt')

        current = offers(catalog)
        for row in current.values():
            verify_release(catalog, row)
        if upgrade_from:
            prior = offers(upgrade_from)
            require(prior.keys() == current.keys(), 'different families')
            changed = 0
            for name, old in prior.items():
                new = current[name]
                if old['digest'] != new['digest']:
                    require(new['version'] > old['version'], name + ' needs a version bump')
                    verify_release(upgrade_from, old, ' Previous')
                    changed += 1
            require(changed, 'expected at least one upgrade')
            print(f'Matched both forks and receipts for {changed} previous releases.')
        print('Matched both forks and receipts for all 14 installed releases.')
        if workflows:
            for key in ('dataFork', 'resourceFork'):
                original = fork(INSTALLED + 'SheepCommander/SheepCommander', key)
                for folder in ('testing', 'restored'):
                    require(fork(DESKTOP + folder + '/SheepCommander', key) == original, folder + key)
            require(fork('/Documents/ScriptDeck/Rehearsal.scpt', 'resourceFork') or
                    fork('/Documents/ScriptDeck/Rehearsal.scpt'), 'missing rehearsal')
            for n in (1, 2):
                receipt = fork(INSTALLED + f'Vault/Entry {n:03}/SheepPkg Receipt')
                require(f'Application SheepMonitor\rVersion {n}\r'.encode() in receipt, 'practice receipt')
            report = fork(DESKTOP + 'PressCheck Report').splitlines()[1:]
            require(report and all(line.split(b'\t')[2] == b'Same' for line in report), 'baseline')
            print(f'Checked Commander copy, restore, script, Vault receipts and {len(report)} unchanged rows.')
        if network:
            base = '/Documents/SheepFetch/Downloads/'
            require(fork(base + 'Greeting') == b'Hello from the QEMU acceptance lab.\r', 'payload')
            require(all(base + n not in files for n in ('Damaged', 'Stall')), 'unexpected failed file')
            require(not any(p.startswith(base) and p.endswith('.part') for p in files), 'partial file')
            print('Checked local HTTP payload and absence of failed and partial files.')
    finally:
        reader.close()


def verify_audio(path):
    import numpy as np
    # Some QEMU WAV recordings retain zero RIFF lengths after clean power-off.
    # Accept only the known PCM layout and read complete frames to actual EOF.
    with path.open('rb') as stream:
        header = stream.read(44)
        require(header[:4] == b'RIFF' and header[8:16] == b'WAVEfmt ' and
                header[36:40] == b'data' and struct.unpack_from('<IHHIIHH', header, 16)
                == (16, 1, 2, 44100, 176400, 4, 16), 'expected stereo 44.1 kHz PCM16')
        hits = 0
        while len(block := stream.read(176400)) == 176400:
            samples = np.frombuffer(block, '<i2').reshape(-1, 2)
            peaks = abs(np.fft.rfft(samples, axis=0)).argmax(axis=0)
            hits += int(all(abs(peaks - [330, 550]) <= 1) and all(samples.max(axis=0) > 500))
        require(hits >= 2, 'missing WaveDeck stereo tones')
        print(f'WaveDeck tone pair present in {hits} one-second windows.')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('image', type=Path)
    parser.add_argument('catalog', type=Path)
    parser.add_argument('--workflows', action='store_true')
    parser.add_argument('--network', action='store_true')
    parser.add_argument('--audio', type=Path)
    parser.add_argument('--upgrade-from', type=Path, help='prior catalog with adjacent packages')
    args = parser.parse_args()
    verify_disk(args.image, args.catalog, args.workflows, args.network, args.upgrade_from)
    if args.audio:
        verify_audio(args.audio)
