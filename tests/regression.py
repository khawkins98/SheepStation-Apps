"""Rebuild committed sources twice in isolation, preserving existing candidates."""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]


def run(directory, *args):
    subprocess.run(args, cwd=directory, check=True)


def git(*args):
    return subprocess.check_output(['git', *args], cwd=root, text=True).strip()


if git('status', '--porcelain'):
    raise SystemExit('Commit local changes before comparing clean copies of HEAD.')
revision = git('rev-parse', 'HEAD')
print('Testing', revision, flush=True)
(root/'build').mkdir(exist_ok=True)
with tempfile.TemporaryDirectory(dir=root/'build') as temp:
    first, second = [Path(temp)/name for name in ('first', 'second')]
    for work in (first, second):
        run(root, 'git', 'clone', '--quiet', '--no-local', '--no-checkout', root, work)
        run(work, 'git', 'checkout', '--quiet', '--detach', revision)
        run(work, 'make', 'test', 'suite', 'setup')
        run(work, 'make', 'verify')
        run(work, 'python3', 'tests/volume_icons.py', 'out/CueSheet.dsk')
        run(work, 'python3', 'tests/depot.py')
        run(work, 'python3', 'tests/corruption.py')
        run(work, 'python3', 'tests/suite.py', 'out/suite', '--negative')
        run(work, 'python3', 'tests/suite.py', 'out/setup', '--negative')
    for file in ['build/Vault/Monitor 1.shp', 'build/Vault/Monitor 2.shp']:
        if (first/file).read_bytes() != (second/file).read_bytes():
            raise SystemExit('Changed package '+file)
    for file in ['out/CueSheet.dsk', 'out/suite/Suite.dsk', 'out/setup/Suite.dsk']:
        with (first/file).open('rb') as a, (second/file).open('rb') as b:
            if a.read(32768) != b.read(32768):
                raise SystemExit('Changed partition map '+file)
    run(first, 'sh', 'tests/declaration.sh')
    run(first, 'python3', 'tests/compare.py', 'out', second/'out')
    run(first, 'python3', 'tests/suite.py', 'out/suite', '--compare', second/'out/suite')
    run(first, 'python3', 'tests/suite.py', 'out/setup', '--compare', second/'out/setup')
print('Host regression passed at', revision)
