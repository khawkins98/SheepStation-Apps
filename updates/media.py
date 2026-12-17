"""Write local HFS media and a separate, preinstalled test fixture."""
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1]/'tools'))
from macbinary import prepare
from disc import wrap
from volume_icon import install as install_icon
from depot import parcel
from hashlib import sha256


def build(base, seed):
    title = 'Sheep Updates'
    packages = base/'updates'
    app = prepare((base/'SheepUpdate.bin').read_bytes(), 'Sheep Update', True, custom_icon=True)
    (base/'Sheep Update.bin').write_bytes(app)
    with tempfile.TemporaryDirectory(dir=base) as tmp:
        home = Path(tmp).resolve()
        disk = home/'disc'
        with disk.open('xb') as f:
            f.truncate(8*1024*1024)

        def h(*args):
            subprocess.run(args, cwd=home, env=dict(os.environ, HOME=str(home)), check=True)

        def copy(data, leaf, mode='-r'):
            src = home/'input'
            src.write_bytes(data)
            target = ':'+title+':'+leaf
            h('hcopy', mode, src, target)
            if mode == '-r':
                check = home/'readback'
                h('hcopy', '-r', target, check)
                if check.read_bytes() != data:
                    raise ValueError(f'HFS readback failed for {leaf}')
                check.unlink()

        h('hformat', '-l', title, disk)
        try:
            install_icon(h, home, 'updates')
            h('hmkdir', ':'+title)
            h('hmkdir', ':'+title+':Packages')
            # SheepPkg falls back to its own directory if Installed is missing.
            # Both front ends must agree even before the first installation.
            h('hmkdir', ':'+title+':Installed')
            copy(app, 'Sheep Update', '-m')
            utility = base/'SheepPkg.bin'
            if not utility.is_file():
                raise ValueError('Missing SheepPkg application')
            pkg = prepare(utility.read_bytes(), 'SheepPkg', True)
            if pkg[69:73] != b'ShP1':
                raise ValueError('Wrong SheepPkg creator')
            copy(pkg, 'SheepPkg', '-m')
            for item in json.loads((packages/'catalog.json').read_text()):
                data = (packages/item['file']).read_bytes()
                if (parcel(data) != (item['name'], item['version']) or
                        sha256(data).hexdigest() != item['sha256']):
                    raise ValueError('Package differs from catalog')
                copy(data, 'Packages:'+item['file'])
            repo = Path(__file__).resolve().parents[1]
            previews = Path(os.environ.get('SHEEP_PREVIEWS', repo.parent/'Assets/previews'))
            for folder in ('Previews', 'Installed:Cues', 'Installed:Vault'):
                h('hmkdir', ':'+title+':'+folder)
            for name, pin in json.loads((repo/'updates/previews.json').read_text()).items():
                data = (previews/(name+'.s16')).read_bytes()
                if len(data) != 360*216*2 or sha256(data).hexdigest() != pin:
                    raise ValueError(f'Check Git LFS preview for {name} in SHEEP_PREVIEWS')
                copy(data, 'Previews:'+name)
            for v in (1, 2):
                leaf = f'Monitor {v}.shp'
                copy((packages/leaf).read_bytes(), 'Installed:Vault:'+leaf)
            copy((repo/'apps/PressView/SDK-LICENSE').read_bytes(), 'Installed:SDK License', '-t')
            subprocess.run([sys.executable, '-B', repo/'tools/samples.py', home/'Cues', '--short'], check=True)
            for clip in sorted((home/'Cues').glob('*.wav')):
                copy(clip.read_bytes(), 'Installed:Cues:'+clip.name)
                h('hattrib', '-t', 'WAVE', '-c', 'TVOD', ':'+title+':Installed:Cues:'+clip.name)
            if seed:
                h('hmkdir', ':'+title+':Installed:SheepMonitor')
                prefix = 'Installed:SheepMonitor:'
                copy(prepare((base/'SheepMonitor.bin').read_bytes(), 'SheepMonitor', True),
                     prefix+'SheepMonitor', '-m')
                v1 = (packages/'Monitor 1.shp').read_bytes()
                receipt = ('SheepPkg 1\rApplication SheepMonitor\rVersion 1\r'
                           f'SHA256 {v1[-32:].hex()}\rHeader {v1[:96].hex()}\r')
                copy(receipt.encode('ascii'), prefix+'SheepPkg Receipt')
        finally:
            h('humount')
        disk.write_bytes(wrap(disk.read_bytes(), title))
        disk.replace(base/('Upgrade.dsk' if seed else title+'.dsk'))


if __name__ == '__main__':
    for seed in (False, True):
        build(Path(sys.argv[1]), seed)
