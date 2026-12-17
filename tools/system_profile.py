"""Build a private companion CD from pinned local runtime archives."""
import argparse
import binascii
from hashlib import sha256
import json
import os
from pathlib import Path
import struct
import subprocess
import tempfile

from depot import download, require
from disc import wrap
from volume_icon import install as install_icon
from catalog import inventory

ROOT = Path(__file__).resolve().parents[1]
PROFILE = json.loads(Path(__file__).with_name('system-profile.json').read_text())


def read_me(count):
    lines = [
        'SHEEP WORKSHOP',
        'Private setup for a disposable English Mac OS 9.2.2 installation.',
        '',
        '1. Keep a stopped copy of the Mac before you make changes.',
        '',
        '2. Open Install Sheep Apps. Install creates Sheep Applications',
        '   on your disk. Verify checks all %d apps and their files.' % count,
        '   Quit the installer. Your apps need no system updates or restart.',
        '',
        '3. Optional system updates',
        '   Open System Updates, then SystemProfile. Choose Check.',
        '   Update CarbonLib keeps the original. If the file is missing,',
        '   restore it before restarting. Never discard the backup.',
        '   Open Installer starts AppleScript 1.8.3 setup. Review the',
        '   destination and terms yourself. Save work before restarting.',
        '',
        '4. After restarting, check RuntimeLab and Identity in System Updates.',
        '   Restore CarbonLib only reverses the Carbon change. Use your',
        '   stopped copy to undo everything.',
        '',
        '5. Quit apps running from this CD. Select it in Finder and press',
        '   Command-Y. Wait for its icon to disappear. Open Sheep Applications',
        '   on your hard disk to begin.',
        '',
        'This private disc includes Apple software. Do not redistribute.',
    ]
    return ('\r'.join(lines)+'\r').encode('mac_roman')


def acquire(row, source, online):
    path = source / row['file']
    if path.is_file():
        with path.open('rb') as stream:
            raw = stream.read(row['bytes']+1)
    else:
        require(online and row['url'], 'Missing local archive, no enabled source for '+path.name)
        raw = download(row['url'], row['bytes'], False)
    require(len(raw) == row['bytes'] and sha256(raw).hexdigest() == row['sha256'],
            'Wrong archive size or hash for '+path.name)
    return raw


def unpack(row, raw, home):
    # Extract the exact bytes we verified, never reopen the original path.
    archive = home / row['file']
    archive.write_bytes(raw)
    subprocess.run(['unar', '-q', '-k', 'visible', '-D', archive], cwd=home, check=True)
    file = home / row['member']
    data = file.read_bytes()
    meta = Path(str(file)+'.rsrc').read_bytes()
    require(meta[50:58] == row['type'].encode(), 'Unexpected Finder type or creator')
    start, size = struct.unpack_from('>II', meta, 42)
    resource = meta[start:start+size]
    require(size and len(resource) == size and data, 'Missing fork')
    header = bytearray(128)
    name = file.name.encode()
    header[1:2+len(name)] = bytes([len(name)])+name
    header[65:74] = meta[50:59]
    if row['type'] == 'INITcbon':
        header[73] = 16
    header[101] = meta[59]
    struct.pack_into('>II', header, 83, len(data), size)
    header[122:124] = bytes([129,129])
    struct.pack_into('>H', header, 124, binascii.crc_hqx(header[:124], 0))
    blob = header + data + bytes(-len(data)%128) + resource + bytes(-size%128)
    require(sha256(blob).hexdigest() == row['macbinary'], 'Unexpected extracted package')
    return blob


def forks(blob):
    d,r = struct.unpack_from('>II', blob, 83)
    pos = 128+d+(-d%128)
    return blob[65:73], blob[128:128+d], blob[pos:pos+r]


def checked_payloads(source, online=False):
    inputs = [(row, acquire(row,source,online)) for row in PROFILE['components']]
    with tempfile.TemporaryDirectory() as tmp:
        home = Path(tmp).resolve()
        return {Path(row['member']).name: unpack(row,raw,home) for row,raw in inputs}


def check_destination(target):
    require(not target.exists() and not target.is_symlink(), 'Choose a new output file')
    parent = target.parent.resolve(strict=True)
    require(not any((folder/'.git').exists() for folder in (parent, *parent.parents)),
            'Choose a private destination outside Git worktrees')
    require(not target.parent.resolve().is_relative_to(ROOT.resolve()),
            'Choose a private destination outside the Apps checkout')


def build(source, target, online=False, *, edition=None):
    require(edition in (None, 'standard', 'extended'), 'Unknown application edition')
    check_destination(target)
    files = checked_payloads(source, online)
    with tempfile.TemporaryDirectory(dir=target.parent) as tmp:
        home = Path(tmp).resolve()
        for app in ('SystemProfile','RuntimeLab'):
            files[app] = (ROOT/'build/probes'/(app+'.bin')).read_bytes()
        files['Identity'] = (ROOT/'build/carbon/Identity.bin').read_bytes()
        disk = home/'disc'
        label = 'Sheep Workshop' if edition else 'System Profile'
        with disk.open('xb') as raw:
            raw.truncate((32 if edition else 16) << 20)

        def h(*args):
            subprocess.run(args, cwd=home, env=dict(os.environ, HOME=str(home)), check=True)

        h('hformat', '-l', label, disk)
        try:
            install_icon(h, home, 'tools')
            prefix = ':'
            if edition:
                # The Apps builder never accepts a runtime payload. Finish its
                # explicit allowlist before adding the separate private folder.
                from suite import APPS, populate, disc_files
                apps = APPS.copy()
                if edition == 'extended':
                    apps['PressView'] = 'PrVw'
                stage = home/'apps'
                stage.mkdir()
                populate(stage, home, h, apps, {})
                guide = read_me(len(apps))
                (home/'guide').write_bytes(guide)
                h('hcopy', '-r', home/'guide', ':Read Me')
                h('hattrib', '-t', 'TEXT', '-c', 'ttxt', ':Read Me')
                h('hmkdir', ':System Updates')
                prefix = ':System Updates:'
            for name, blob in files.items():
                (home/'payload').write_bytes(blob)
                h('hcopy','-m',home/'payload',prefix+name)
                h('hcopy','-m',prefix+name,home/'check')
                require(forks((home/'check').read_bytes()) == forks(blob), 'Disc readback failed')
                (home/'check').unlink()
        finally:
            h('humount')
        image = wrap(disk.read_bytes(), label)
        # Re-read the normalized image independently. The runtime payload
        # must remain outside the application tree the guest installer copies.
        catalog = inventory(image[32768:])
        expected = {prefix[1:]+name for name in files}
        expected.add('Icon\r')
        if edition:
            expected.update(disc_files(apps, True))
            expected.add('Read Me')
            meta, hashes = catalog.get('Read Me', (b'', ()))
            require(meta[4:12] == b'TEXTttxt' and hashes[0] == sha256(guide).hexdigest(),
                    'Wrong guide')
        require(set(catalog) == expected, 'Unexpected disc paths')
        for name, blob in files.items():
            meta, hashes = catalog[prefix[1:]+name]
            kind, data, resource = forks(blob)
            require(meta[4:12] == kind and hashes == (sha256(data).hexdigest(),
                    sha256(resource).hexdigest()), 'Unexpected profile file '+name)
        disk.write_bytes(image)
        disk.chmod(0o600)
        os.link(disk, target)
        print(PROFILE['profile'], sha256(image).hexdigest(), target)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('source', type=Path)
    parser.add_argument('target', type=Path, nargs='?')
    parser.add_argument('--check', action='store_true',
                        help='Verify both archives and their extracted forks without building a disc')
    parser.add_argument('--online', action='store_true', help='Allow configured HTTPS sources for missing archives')
    parser.add_argument('--with-apps', choices=('standard', 'extended'),
                        help='Also include the matching Sheep Apps installer on the private image')
    args = parser.parse_args()
    if args.check and args.with_apps:
        parser.error('--with-apps cannot build applications during --check')
    if not args.check and args.target is None:
        parser.error('Supply either --check or a new output filename')
    try:
        if args.check:
            if args.target is not None:
                check_destination(args.target.absolute())
            for name in checked_payloads(args.source, args.online):
                print('Verified', name)
        else:
            build(args.source, args.target.absolute(), args.online, edition=args.with_apps)
    except (ValueError, OSError, subprocess.CalledProcessError) as exc:
        parser.exit(1, f'System Profile: {exc}\n')
