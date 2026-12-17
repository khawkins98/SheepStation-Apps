"""Assemble the explicit distribution inventory, checking every HFS import."""
import argparse
import json
import os
from pathlib import Path
import subprocess
import tempfile

from artwork_check import check as verify_art, resources
from record_dictionary import SUITES, dictionary
from artwork import CATALOG
from disc import wrap
from volume_icon import install as install_icon
from macbinary import prepare
from verify import CLIPS, inspect_app, sha

ROOT = Path(__file__).resolve().parents[1]
APPS = dict(CueSheet="CuSh", SheepShell="ShL1", SheepDisk="AtL1",
            SheepMonitor="MnL1", SheepCommander="CmD1", SheepArchive="ShA1",
            SheepEdit="ShE1", SheepFetch="ShF1", SheepPkg="ShP1", Scout="ScOt",
            ScriptDeck="ScD1", WaveDeck="WvDk", PressCheck="PrCk", TimeCapsule="TmC1")


def check_inventory(directory, names, complete=True):
    if directory.is_symlink():
        raise ValueError('Unsafe suite directory')
    for item in directory.iterdir():
        if item.name not in names or item.is_symlink() or not item.is_file():
            raise ValueError('Unexpected suite entry '+item.name)
    if complete and {p.name for p in directory.iterdir()} != set(names):
        raise ValueError('Missing suite files')


def disc_files(apps, installer=False):
    """Only these paths belong on a normal application disc."""
    paths = {'Applications:'+('Player:' if name == 'CueSheet' else '')+name
             for name in apps}
    paths.update('Applications:Cues:'+clip for clip in CLIPS)
    paths.update('Applications:Vault:Monitor %d.shp' % version for version in (1, 2))
    if 'PressView' in apps:
        paths.add('Applications:SDK License')
    if installer:
        from setup_disc import TITLE
        paths.add(TITLE)
    return paths


def assemble(stage, apps, setup=None):
    disk = stage/'Suite.dsk'
    with disk.open('xb') as f:
        f.truncate(16*1024*1024)
    home = stage/'work'
    home.mkdir()
    def h(*args):
        subprocess.run(args, check=True, env=dict(os.environ, HOME=str(home)))
    h('hformat', '-l', 'Sheep Apps', disk)
    try:
        install_icon(h, home, 'apps')
        forks = populate(stage, home, h, apps, setup)
    finally:
        h('humount')
    from catalog import inventory
    image = wrap(disk.read_bytes(), 'Sheep Apps')
    if set(inventory(image[32768:])) != disc_files(apps, setup is not None) | {'Icon\r'}:
        raise ValueError('Unexpected file on the application disc')
    disk.write_bytes(image)
    return forks


def verify_dictionary(name, path):
    # Comparing forks alone cannot catch a Rez input accidentally omitted
    # from both the original build and its HFS readback.
    for source, *terms in SUITES:
        if Path(source).parent.name == name:
            if resources(path).get((b'aete', 0)) != dictionary(*terms):
                raise ValueError(f'Missing or outdated Apple Event dictionary for {name}')


def populate(stage, home, h, apps, setup):
    """Write only the application tree to a fresh volume, then seal its install list."""
    forks = {}
    payload = []
    base = ':Applications:'
    h('hmkdir', ':Applications')
    for folder in ('Player', 'Cues', 'Vault'):
        h('hmkdir', base+folder)
    for name, creator in apps.items():
        src = (ROOT/'build'/(name+'.bin')).read_bytes()
        data = prepare(src, name, True)
        flags = inspect_app(data, name, creator.encode())
        mb = stage/(name+'.bin')
        mb.write_bytes(data)
        if CATALOG[name][0]!=creator or flags['flags'][0]&0x21!=0x20:
            raise ValueError('Bad Finder registration for '+name)
        verify_art(name, mb)
        dest = base+('Player:' if name == 'CueSheet' else '')+name
        payload.append(dest)
        h('hcopy', '-m', mb, dest)
        check = home/mb.name
        h('hcopy', '-m', dest, check)
        if inspect_app(check.read_bytes(), name, creator.encode()) != flags:
            raise ValueError('HFS fork or metadata mismatch for '+name)
        verify_dictionary(name, check)
        forks[name] = flags
    if 'PressView' in apps:
        license_file = ROOT/'apps/PressView/SDK-LICENSE'
        payload.append(base+'SDK License')
        h('hcopy', '-t', license_file, base+'SDK License')
    for folder, parent, names in [('Cues', 'out', CLIPS),
                                   ('Vault', 'build', ('Monitor 1.shp', 'Monitor 2.shp'))]:
        for name in names:
            src = ROOT/parent/folder/name
            dest = base+folder+':'+name
            payload.append(dest)
            h('hcopy', '-r', src, dest)
            if folder == 'Cues':
                h('hattrib', '-t', 'WAVE', '-c', 'TVOD', dest)
            h('hcopy', '-r', dest, home/name)
            if src.read_bytes() != (home/name).read_bytes():
                raise ValueError('HFS data mismatch for '+name)
    if setup is not None:
        from setup_disc import add_setup
        setup.update(add_setup(home, h, payload, apps))
    return forks


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--pressview', action='store_true')
    parser.add_argument('--setup', action='store_true')
    args = parser.parse_args()
    apps = APPS.copy()
    if args.pressview:
        apps['PressView'] = 'PrVw'
    def git(*args):
        return subprocess.check_output(['git', *args], cwd=ROOT, text=True).strip()
    out = ROOT/'out'/('extended' if args.pressview else 'suite')
    if args.setup:
        out = ROOT/'out'/('setup-extended' if args.pressview else 'setup')
    with tempfile.TemporaryDirectory(dir=ROOT/'build') as temp:
        stage = Path(temp)
        setup = {} if args.setup else None
        forks = assemble(stage, apps, setup)
        files = {p.name:sha(p.read_bytes()) for p in stage.iterdir() if p.is_file()}
        info = dict(applications=forks, files=files, revision=git('rev-parse','HEAD'),
                    dirty=bool(git('status','--porcelain')),
                    compiler=(ROOT/'tools/retro68.lock').read_text().strip())
        if args.setup:
            info['installer'] = setup
        if args.pressview:
            info['classic_sdk'] = (ROOT/'tools/classic-sdk.lock').read_text().strip()
            license_file = 'SDK-LICENSE'
            (stage/license_file).write_bytes((ROOT/'apps/PressView'/license_file).read_bytes())
            files[license_file] = sha((stage/license_file).read_bytes())
        manifest = stage/'manifest.json'
        manifest.write_text(json.dumps(info, indent=2, sort_keys=True)+'\n')
        sums = dict(files, **{'manifest.json':sha(manifest.read_bytes())})
        (stage/'SHA256SUMS').write_text(''.join(f'{v}  {k}\n' for k,v in sorted(sums.items())))
        out.mkdir(exist_ok=True, parents=True)
        # Refuse stale artifacts without deleting a developer's files.
        names = [*sums, 'SHA256SUMS']
        check_inventory(out, names, complete=False)
        for k in names:
            os.replace(stage/k, out/k)
        print(out, len(apps), 'applications, manifest SHA256', sums['manifest.json'])


if __name__ == '__main__':
    main()
