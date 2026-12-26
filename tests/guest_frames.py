"""Read native guest PNGs and print the application checker's JSON report."""
import argparse
from hashlib import sha256
from io import BytesIO
import json
from pathlib import Path

SMALL = (640, 480)
WIDE = (1024, 768)


def require(ok, reason):
    if not ok:
        raise ValueError(reason)


def run(description, check):
    """Call check with a reader returning (desktop size, RGB bytes, PNG SHA-256)."""
    parser = argparse.ArgumentParser(description=description)
    parser.add_argument('captures', type=Path)
    args = parser.parse_args()
    try:
        from PIL import Image
    except ImportError:
        parser.error('use a Python environment with Pillow')

    def read(name):
        data = (args.captures / (name + '.png')).read_bytes()
        with Image.open(BytesIO(data), formats=['PNG']) as image:
            require(image.size in (SMALL, WIDE) and image.mode == 'RGB'
                    and not image.is_animated, 'expected a native RGB PNG')
            image.verify()
        with Image.open(BytesIO(data), formats=['PNG']) as image:
            return image.size, image.tobytes(), sha256(data).hexdigest()

    try:
        print(json.dumps(check(read), indent=2))
    except (ValueError, OSError, Image.DecompressionBombError) as exc:
        parser.error(str(exc))
