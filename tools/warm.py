"""Inspect a Retro68 PPC application, optionally compare it or run via Shared Files."""
import argparse
from contextlib import contextmanager
import json
import os
from pathlib import Path
import subprocess
import tempfile

from verify import inspect_app


def describe(blob):
    if len(blob) < 128 or not 1 <= blob[1] <= 63 or blob[120:122] != b'\0\0':
        raise ValueError("expected a MacBinary application without a secondary header")
    name = blob[2:2+blob[1]].decode("mac_roman")
    report = inspect_app(blob, name, blob[69:73])
    data, resource = (int.from_bytes(blob[i:i+4], 'big') for i in (83, 87))
    if data < 12:
        raise ValueError("truncated PowerPC header")
    return dict(name=name, data_bytes=data, resource_bytes=resource, **report)


def compare(expected, received):
    # LaunchAPPL renames the application and Finder can update icon flags.
    return [key for key in ('creator', 'data', 'resource') if received[key] != expected[key]]


@contextmanager
def exchange(folder):
    # Never overwrite pending channel messages, including dangling symlinks.
    lock = folder / '.sheep-warm'
    lock.mkdir()
    try:
        for name in ('in_channel', 'in_channel_1', 'out_channel', 'out_channel_1'):
            if os.path.lexists(folder / name):
                raise ValueError(f"busy shared folder ({name}), use a clean scratch share")
        yield
    finally:
        lock.rmdir()


def launch(blob, folder):
    image = Path(__file__).with_name('retro68.lock').read_text().strip()
    # Send the verified bytes even when another build finishes during launch.
    with exchange(folder), tempfile.TemporaryDirectory() as work:
        app = Path(work) / 'Trial.bin'
        app.write_bytes(blob)
        # SharedFileStream may wait for a reader before LaunchAPPL's own
        # application timeout begins. Bound the whole client inside Docker.
        subprocess.run([
            'docker', 'run', '--rm', '--pull=never', '--platform', 'linux/amd64', '--network=none',
            '-v', f'{folder.resolve()}:/exchange', '-v', f'{app}:/Trial.bin:ro',
            image, 'timeout', '-k', '5', '60', 'LaunchAPPL', '-e', 'shared',
            '--shared-directory', '/exchange', '-t', '45', '/Trial.bin'
        ], check=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('app', type=Path)
    action = parser.add_mutually_exclusive_group()
    action.add_argument('--compare', type=Path, help='guest copy returned as MacBinary')
    action.add_argument('--share', type=Path, help='dedicated developer exchange directory')
    args = parser.parse_args()
    try:
        blob = args.app.read_bytes()
        expected = describe(blob)
        print(json.dumps(expected, indent=2), flush=True)
        if args.compare:
            differences = compare(expected, describe(args.compare.read_bytes()))
            if differences:
                parser.error('mismatch in ' + ', '.join(differences))
            print('Creator and both forks match.')
        if args.share:
            launch(blob, args.share)
    except subprocess.CalledProcessError as error:
        if error.returncode == 124:
            parser.error('LaunchAPPL timed out. Check the guest server and use a clean scratch share.')
        parser.error(f'LaunchAPPL container exited with status {error.returncode}')
    except (OSError, ValueError) as error:
        parser.error(str(error))


if __name__ == '__main__':
    main()
