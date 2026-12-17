"""Check an exact distribution inventory. Compare two builds when requested."""
import argparse
import json
from pathlib import Path
import sys
import shutil
import tempfile
sys.path.insert(0, str(Path(__file__).resolve().parents[1]/'tools'))
from volume_icons import verify as verify_icon
from suite import APPS, check_inventory, disc_files
from setup_disc import TITLE
from artwork_check import check as verify_art
from verify import inspect_app, sha
from suite import verify_dictionary


def check_setup(image, manifest):
    # Read the final optical image independently of the importer's hcopy round trip.
    files = verify_icon(image, 'apps')
    files.pop('Icon\r')
    if set(files) != disc_files(manifest['applications'], 'installer' in manifest):
        raise ValueError('Unexpected disc paths')
    applications = dict(manifest['applications'])
    if 'installer' in manifest:
        applications[TITLE] = manifest['installer']
    actual = {}
    for path, (meta, hashes) in files.items():
        name = path.split(':')[-1]
        if meta[4:8] != b'APPL':
            continue
        if name in actual or (name == TITLE) != (':' not in path):
            raise ValueError('Unexpected application placement')
        actual[name] = dict(type='APPL', creator=meta[8:12].decode('ascii'),
                            flags=list(meta[12:14]), data=hashes[0], resource=hashes[1])
    if actual != applications:
        raise ValueError('Disc application mismatch')
    if 'installer' in manifest and applications[TITLE]['creator'] != 'SsU1':
        raise ValueError('Unexpected installer signature')
    if 'installer' in manifest and applications[TITLE]['flags'][0] & 0x25 != 0x24:
        raise ValueError('Missing installer bundle or custom icon, or stale initialization')


def check(directory, pin=None):
    if (directory/'manifest.json').is_symlink() or not (directory/'manifest.json').is_file():
        raise ValueError('Invalid manifest file')
    raw = (directory/'manifest.json').read_bytes()
    if pin is not None and sha(raw) != pin:
        raise ValueError('Mismatch against trusted manifest digest')
    m = json.loads(raw)
    apps = APPS.copy()
    files = {'Suite.dsk'}
    if 'classic_sdk' in m:
        apps['PressView'] = 'PrVw'
        files.add('SDK-LICENSE')
    files.update(name+'.bin' for name in apps)
    if set(m['files']) != files or set(m['applications']) != set(apps):
        raise ValueError('Unexpected inventory')
    check_inventory(directory, files | {'manifest.json','SHA256SUMS'})
    sums = dict(m['files'], **{'manifest.json':sha(raw)})
    expected = ''.join(f'{v}  {k}\n' for k,v in sorted(sums.items()))
    if (directory/'SHA256SUMS').read_bytes() != expected.encode():
        raise ValueError('Checksum inventory mismatch')
    for file in sorted(files):
        if sha((directory/file).read_bytes()) != m['files'][file]:
            raise ValueError('Digest mismatch for '+file)
    check_setup((directory/'Suite.dsk').read_bytes(), m)
    for name, creator in apps.items():
        data = (directory/(name+'.bin')).read_bytes()
        if inspect_app(data, name, creator.encode()) != m['applications'][name]:
            raise ValueError('Metadata mismatch for '+name)
        if data[73]&0x21 != 0x20:
            raise ValueError('Missing bundle flag or stale initialization for '+name)
        verify_art(name, directory/(name+'.bin'))
        verify_dictionary(name, directory/(name+'.bin'))
    print(directory, len(apps), 'verified apps, manifest', sha(raw))
    return m


def negative(directory):
    pin = sha((directory/'manifest.json').read_bytes())
    with tempfile.TemporaryDirectory() as temp:
        copy = Path(temp)/'fixture'
        shutil.copytree(directory, copy)
        def reject(name, message, digest=pin):
            try:
                check(copy, digest)
            except ValueError as exc:
                if str(exc) != message:
                    raise
                print('Rejected', name)
            else:
                raise RuntimeError('Accepted changed '+name)

        # A stale dictionary can be internally consistent with the manifest.
        # Test that check directly, without failing on a file digest first.
        for name in ('SheepDisk', 'SheepMonitor', 'SheepCommander'):
            try:
                verify_dictionary(name, copy/'Scout.bin')
            except ValueError as exc:
                if str(exc) != 'Missing or outdated Apple Event dictionary for '+name:
                    raise
            else:
                raise RuntimeError('Accepted unrelated resources for '+name)

        reject('empty pin', 'Mismatch against trusted manifest digest', '')
        (copy/'helper').touch()
        reject('helper', 'Unexpected suite entry helper')
        (copy/'helper').unlink()
        (copy/'Scout.bin').unlink()
        (copy/'Scout.bin').symlink_to((directory/'Scout.bin').resolve())
        reject('symlink', 'Unexpected suite entry Scout.bin')
        (copy/'Scout.bin').unlink()
        shutil.copyfile(directory/'Scout.bin', copy/'Scout.bin')
        for name, message in [('SHA256SUMS', 'Checksum inventory mismatch'),
                              ('Suite.dsk', 'Digest mismatch for Suite.dsk'),
                              ('SheepShell.bin', 'Digest mismatch for SheepShell.bin'),
                              ('manifest.json', 'Mismatch against trusted manifest digest')]:
            path = copy/name
            with path.open('r+b') as f:
                byte = f.read(1)[0]
                f.seek(0)
                f.write(bytes([byte ^ 1]))
            reject(name, message)
            shutil.copyfile(directory/name, path)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('directory', type=Path)
    parser.add_argument('--pin')
    parser.add_argument('--compare', type=Path)
    parser.add_argument('--negative', action='store_true')
    args = parser.parse_args()
    first = check(args.directory, args.pin)
    if args.negative:
        negative(args.directory)
    if args.compare:
        second = check(args.compare)
        if first['dirty'] or second['dirty']:
            raise SystemExit('Compare clean revisions only')
        for key in ('revision','compiler','classic_sdk','applications','installer'):
            if first.get(key) != second.get(key):
                raise SystemExit('Mismatch in '+key)
        print('Matching revision, toolchain, application forks and Finder metadata')
