"""Build offline SheepFetch media for rejected lists and equal-length edits."""
import argparse
import json
import os
from pathlib import Path
import subprocess
import sys

from trial_image import ROOT, build_trial, sha


def samples():
    original = b'approved\r'
    changed = b'Approved\r'
    row = f'Note.txt\t{len(original)}\t{sha(original)}\thttps://example.invalid/Note.txt\r'
    return {
        'Fetch List': row.encode('ascii'),
        'Invalid': row.replace('Note.txt', 'Other.txt', 1).encode('ascii') + b'Missing fields\r',
        'Changed:Note.txt': changed,
        'Original:Note.txt': original,
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('suite', type=Path)
    parser.add_argument('output', type=Path)
    parser.add_argument('--pin', required=True)
    args = parser.parse_args()
    subprocess.run([sys.executable, '-B', ROOT / 'tests/suite.py', args.suite,
                    '--pin', args.pin], check=True)
    raw = (args.suite / 'manifest.json').read_bytes()
    app = (args.suite / 'SheepFetch.bin').read_bytes()
    if sha(raw) != args.pin or sha(app) != json.loads(raw)['files']['SheepFetch.bin']:
        raise ValueError('Suite changed after verification')
    image = build_trial('Fetch Trial', {'SheepFetch': app}, raw=samples())
    with args.output.open('xb') as output:
        os.fchmod(output.fileno(), 0o400)
        output.write(image)
    for name, data in samples().items():
        print(name, len(data), sha(data))
    print('SHA-256', sha(image), args.output)


if __name__ == '__main__':
    main()
