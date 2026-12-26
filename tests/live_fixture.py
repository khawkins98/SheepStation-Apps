"""Build a private optical disc pairing MonitorLive with SheepCount."""
import argparse
import os
from pathlib import Path
from trial_image import ROOT, build_trial, sha
from macbinary import prepare


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('output', type=Path)
    args = parser.parse_args()
    base = ROOT / 'build/live'
    files = {}
    for name, creator in [('MonitorLive', b'MnL1'), ('SheepCount', b'Sct1')]:
        binary = (base / (name + '.bin')).read_bytes()
        if binary[69:73] != creator:
            raise ValueError('Unexpected creator for ' + name)
        files[name] = prepare(binary, name)
        print(name, 'MacBinary SHA-256', sha(binary))
    image = build_trial('Monitor Trial', files)
    with args.output.open('xb') as output:
        os.fchmod(output.fileno(), 0o400)
        output.write(image)
    print('SHA-256', sha(image), args.output)


if __name__ == '__main__':
    main()
