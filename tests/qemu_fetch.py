"""Generate three controlled test rows or serve only their fixed payload over standard I/O."""
import argparse
import hashlib
import os
import time
from pathlib import Path
import subprocess
import sys
import tempfile

PAYLOAD = b'Hello from the QEMU acceptance lab.\r'


def disc(output):
    sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
    from disc import wrap
    with tempfile.TemporaryDirectory() as temp:
        def run(*args):
            subprocess.run(args, cwd=temp, env=dict(os.environ, HOME=temp), check=True)

        volume = Path(temp) / 'fixture'
        volume.write_bytes(bytes(2 * 1024 * 1024))
        run('hformat', '-l', 'Web Trial', volume)
        try:
            good = hashlib.sha256(PAYLOAD).hexdigest()
            rows = [('Greeting', good, 'hello'), ('Damaged', '0' * 64, 'hello'),
                    ('Stall', good, 'stall')]
            listing = Path(temp) / 'list'
            listing.write_bytes(''.join(
                f'{name}\t{len(PAYLOAD)}\t{digest}\thttp://10.0.2.100/{route}\r'
                for name, digest, route in rows).encode('ascii'))
            run('hcopy', '-r', listing, ':Fetch List')
        finally:
            run('humount')
        with output.open('xb') as target:
            target.write(wrap(volume.read_bytes(), 'Web Trial'))


def serve():
    # QEMU starts one fixed helper per connection. Never interpret a URL as
    # a path or pass any part of the guest request to a shell.
    stream = sys.stdin.buffer
    line = stream.readline(2048)
    if not line.startswith((b'GET /hello HTTP/', b'GET /stall HTTP/')):
        return
    for _ in range(50):
        if stream.readline(2048) in (b'\r\n', b'\n'):
            sys.stdout.buffer.write(
                b'HTTP/1.0 200 OK\r\nContent-Type: application/octet-stream\r\n'
                + f'Content-Length: {len(PAYLOAD)}\r\n'.encode()
                + b'Connection: close\r\n\r\n' + PAYLOAD)
            if line.startswith(b'GET /stall '):
                sys.stdout.buffer.flush()
                time.sleep(23)
            return


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument('--serve', action='store_true')
    mode.add_argument('--disc', type=Path)
    args = parser.parse_args()
    if args.serve:
        serve()
    else:
        disc(args.disc)
