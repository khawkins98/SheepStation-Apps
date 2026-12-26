"""Measure SheepFetch's empty queue and palettes in native guest PNGs."""
import argparse
from hashlib import sha256
from io import BytesIO
import json
from pathlib import Path

SMALL = (640, 480)
WIDE = (1024, 768)
# Expected content origins from prepareViews in apps/SheepFetch/Views.h.
COMPACT = (383, 134)
BESIDE = (760, 208)
STEPS = (
    ('fresh', SMALL, None),
    ('show', SMALL, COMPACT),
    ('reopen', SMALL, COMPACT),
    ('both', SMALL, COMPACT),
    ('activated', SMALL, COMPACT),
    ('closed', SMALL, None),
    ('wideHidden', WIDE, None),
    ('wideShow', WIDE, BESIDE),
    ('wideMoved', WIDE, 'moved'),
    ('wideRestored', WIDE, 'restored'),
    ('shrunk', SMALL, COMPACT),
)


def require(ok, reason):
    if not ok:
        raise ValueError(reason)


def measure(size, rgb):
    """Use app-painted surfaces only. Leave window chrome to the reviewer."""
    width, height = size
    require(size in (SMALL, WIDE), 'unexpected desktop size')
    require(len(rgb) == width * height * 3, 'incomplete RGB frame')
    # Separate RGB triples so a colour cannot match across pixel boundaries.
    # All four sampled colours have three nonzero channels.
    buf = bytearray(width * height * 4)
    for channel in range(3):
        buf[channel::4] = rgb[channel::3]

    # Fetch.c paints a 127-pixel sidebar and a row of column headings.
    # Require the sidebar and the visible portion of the headings so an
    # empty desktop or an obscuring Finder window cannot pass as Hide.
    x, y = (8, 48) if size == SMALL else (16, 208)

    def pixels(color, left, top, w, h):
        return sum(buf[i:i + 4*w].count(color)
                   for i in range(4*(width*top+left), 4*(width*(top+h)+left), 4*width))

    require(pixels(b'\xe1\xe7\xee', x+4, y+91, 127, 179) >= 19000,
            'queue sidebar missing or covered')
    blue = b'\x35\x4e\x6b'
    count = buf.count(blue)
    origin = None
    if count:
        # A partial or differently coloured frame is ambiguous. Allow for
        # the heading text and pointer within the 248 by 24 blue rectangle.
        require(5300 <= count <= 5952, 'partial or ambiguous Transfer Info')
        start = buf.find(blue)
        top, left = divmod(start // 4, width)
        require(left+248 <= width and 48 <= top <= height-254
                and pixels(blue, left, top, 248, 24) == count,
                'Transfer Info outside usable bounds or obscured')
        origin = (left, top)
    columns = 580 if size == WIDE else (230 if origin else 480)
    require(pixels(b'\xd5\xd9\xde', x+133, y+70, columns, 19) >= columns*16,
            'queue headings missing or covered')
    chart = buf.count(b'\xe9\xef\xf3')
    if chart:
        require(size == SMALL and chart >= 6600
                and pixels(b'\xe9\xef\xf3', 23, 397, 230, 33) == chart,
                'partial or misplaced Rate Meter')
    return origin, bool(chart)


def check(frames):
    moved = None
    results = []
    for name, size, wanted in STEPS:
        try:
            actual, rgb, digest = frames(name)
            require(actual == size, f'expected {size}, got {actual}')
            origin, meter = measure(size, rgb)
            require(meter == (name == 'both'), 'unexpected Rate Meter visibility')
            if wanted == 'moved':
                require(origin and origin[0] >= 750 and origin[1] >= 400,
                        'move Transfer Info near the bottom right')
                moved = origin
            else:
                expected = moved if wanted == 'restored' else wanted
                require(origin == expected, f'expected Transfer Info {expected}, got {origin}')
            results.append(dict(step=name, desktop=size, transfer=origin, meter=meter, sha256=digest))
        except (ValueError, OSError, SyntaxError) as exc:
            raise ValueError(f'{name}.png: {exc}') from exc
    return results


def main():
    parser = argparse.ArgumentParser(description=__doc__)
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


if __name__ == '__main__':
    main()
