"""Compile the fixed install list from MacBinary exports of the new disc."""
from pathlib import Path
import re
import subprocess
from artwork import rez
from artwork_check import resources
from macbinary import prepare
from verify import inspect_app, sha

ROOT = Path(__file__).resolve().parents[1]
FOLDERS = ('', 'Player', 'Cues', 'Vault', 'Installed')
TITLE = 'Install Sheep Apps'
ICON_KINDS = ('ICN#', 'icl4', 'icl8', 'ics#', 'ics4', 'ics8')
CUSTOM_ICON = -16455


def row(folder, name, data):
    if (folder not in FOLDERS or not re.fullmatch(r'[A-Za-z0-9][A-Za-z0-9 ._-]{0,30}', name)
            or len(data) < 128 or data[1] != len(name) or data[2:2+len(name)] != name.encode()):
        raise ValueError('Invalid setup file')
    d = int.from_bytes(data[83:87], 'big')
    r = int.from_bytes(data[87:91], 'big')
    start = 128 + (d+127)//128*128
    if not d or max(d, r) > 16*1024*1024 or len(data) < start+r:
        raise ValueError('Invalid setup fork')
    kind, creator = data[65:69].hex(), data[69:73].hex()
    return (f'    {{"{name}", {FOLDERS.index(folder)}, 0x{kind}, 0x{creator}, '
            f'{{{d}, {r}}}, {{"{sha(data[128:128+d])}", "{sha(data[start:start+r])}"}}}},')


def setup_icons(package):
    # Share SheepPkg's package artwork, with a separate Finder registration
    # so opening one application cannot accidentally select the other.
    items = resources(package)
    if items[b'BNDL', 128][:4] != b'ShP1':
        raise ValueError('Missing SheepPkg registration')
    icons = rez('SsU1', 0, bytes([len(TITLE)]) + TITLE.encode())
    icons += rez('BNDL', 128, b'SsU1' + items[b'BNDL', 128][4:])
    icons += rez('FREF', 128, items[b'FREF', 128])
    # A read-only CD has no writable Desktop database. Finder can load the
    # custom family directly even before it learns the SsU1 registration.
    for tag in ICON_KINDS:
        icons += rez(tag, CUSTOM_ICON, items[tag.encode(), 128])
        icons += rez(tag, 128, items[tag.encode(), 128])
    return icons


def add_setup(home, h, files, apps):
    rows = []
    for i, dest in enumerate(files):
        folder, name = dest.removeprefix(':Applications:').rpartition(':')[::2]
        export = home/f'payload-{i}.bin'
        h('hcopy', '-m', dest, export)
        rows.append(row(folder, name, export.read_bytes()))
    build = ROOT/'build/setup'
    build.mkdir(exist_ok=True)
    (build/'SetupIcons.r').write_text(setup_icons(home/'SheepPkg.bin'))
    (build/'InstallPlan.h').write_text(
        f'#define APP_COUNT {len(apps)}\nstatic const char *folders[] = {{'
        + ', '.join(f'"{f}"' for f in FOLDERS) + '};\nstatic const Entry plan[] = {\n'
        + '\n'.join(rows)+'\n};\n')
    subprocess.run(['make', 'setup-binary'], cwd=ROOT, check=True)
    source = home/'Setup.bin'
    source.write_bytes(prepare((build/'SheepSetup.bin').read_bytes(), TITLE, True, custom_icon=True))
    expected = inspect_app(source.read_bytes(), TITLE, b'SsU1')
    h('hcopy', '-m', source, ':'+TITLE)
    check = home/'Check.bin'
    h('hcopy', '-m', ':'+TITLE, check)
    if inspect_app(check.read_bytes(), TITLE, b'SsU1') != expected:
        raise ValueError('Installer round trip failed')
    installed = resources(check)
    if not expected['flags'][0] & 0x04 or any(
            installed.get((kind.encode(), CUSTOM_ICON)) != installed[kind.encode(), 128]
            for kind in ICON_KINDS):
        raise ValueError('Missing or inconsistent installer icon')
    return expected
