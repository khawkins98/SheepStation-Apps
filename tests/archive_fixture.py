"""Package an intact practice release beside a copy with a damaged trailer."""
import argparse
import json
import os
from pathlib import Path
import subprocess
import sys

from trial_image import ROOT, build_trial, forks, sha
sys.path.insert(0, str(ROOT / 'apps/TimeCapsule'))
from vault import archive


def build(app, good):
    bad = good[:-1] + bytes([good[-1] ^ 1])
    return build_trial('Archive Trial', {'SheepArchive': app},
                       raw={'Bad.shp': bad, 'Good.shp': good})


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('suite', type=Path)
    parser.add_argument('output', type=Path)
    parser.add_argument('--pin', required=True)
    args = parser.parse_args()
    subprocess.run([sys.executable, '-B', ROOT / 'tests/suite.py', args.suite,
                    '--pin', args.pin], check=True)
    raw = (args.suite / 'manifest.json').read_bytes()
    app = (args.suite / 'SheepArchive.bin').read_bytes()
    monitor = args.suite / 'SheepMonitor.bin'
    original = monitor.read_bytes()
    files = json.loads(raw)['files']
    if (sha(raw) != args.pin or sha(app) != files['SheepArchive.bin']
            or sha(original) != files['SheepMonitor.bin']):
        raise ValueError('Suite changed after verification')
    good = archive(monitor, 1)
    data, resource = forks(original)
    split = 96 + int.from_bytes(original[83:87], 'big')
    if sha(good[96:split]) != data or sha(good[split:-32]) != resource:
        raise ValueError('Practice release differs from original')
    image = build(app, good)
    with args.output.open('xb') as output:
        os.fchmod(output.fileno(), 0o400)
        output.write(image)
    print('SheepMonitor data and resource SHA-256', *forks(original))
    print('SHA-256', sha(image), args.output)


if __name__ == '__main__':
    main()
