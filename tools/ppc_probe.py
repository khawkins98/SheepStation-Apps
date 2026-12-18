"""Build a uniquely tagged PowerPC decoder probe and optionally check its guest reply."""
import argparse
from pathlib import Path
import secrets
import subprocess
import sys
import tempfile

from warm import describe


def verify_result(token, output):
    # warm.py also prints the fork manifest and the client can log diagnostics.
    rows = [line for line in output.splitlines(keepends=True) if line.startswith(b'PPC ')]
    expected = f'PPC {token} -32768 -32768 0 0 32512 32512'.encode()
    if len(rows) != 1 or rows[0] not in (expected+b'\r', expected+b'\n', expected+b'\r\n'):
        raise ValueError('missing, duplicate, stale or incorrect PowerPC result')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--share', type=Path, help='dedicated scratch folder with a waiting server')
    args = parser.parse_args()
    if args.share and not args.share.is_dir():
        parser.error('expected an existing private scratch directory')
    root = Path(__file__).resolve().parents[1]
    (root/'build').mkdir(exist_ok=True)
    folder = Path(tempfile.mkdtemp(prefix='probe-', dir=root/'build'))
    token = secrets.token_hex(16)
    image = (root/'tools/retro68.lock').read_text().strip()
    try:
        subprocess.run([
            'docker', 'run', '--rm', '--pull=never', '--platform', 'linux/amd64', '--network=none',
            '-v', f'{root}:/src:ro', '-v', f'{folder}:/src/build', '-w', '/src', image,
            'sh', '-ec', f'cmake -S . -B build -DPPC_PROBE_ID={token} -DCMAKE_BUILD_TYPE=Release '
            '-DCMAKE_TOOLCHAIN_FILE=/Retro68-build/toolchain/powerpc-apple-macos/cmake/retroppc.toolchain.cmake '
            '&& cmake --build build --target Probe_APPL'
        ], check=True)
        app = folder/'Probe.bin'
        print(app, token, describe(app.read_bytes()), flush=True)
        if args.share:
            output = subprocess.check_output([sys.executable, root/'tools/warm.py', app, '--share', args.share])
            (folder/'result.log').write_bytes(output)
            verify_result(token, output)
            print('Verified PowerPC decoder result', token)
    except (OSError, ValueError, subprocess.CalledProcessError) as error:
        parser.error(str(error))


if __name__ == '__main__':
    main()
