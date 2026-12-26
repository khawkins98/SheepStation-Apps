"""Synthetic painted areas only. No Pillow or guest required."""
import unittest
from fetch_guest import check, SMALL, WIDE


def frame(size=SMALL, inspector=None, meter=False):
    width, height = size
    rgb = bytearray(width * height * 3)

    def paint(x, y, w, h, color):
        for row in range(y, y+h):
            i = 3 * (row * width + x)
            rgb[i:i+3*w] = bytes.fromhex(color) * w

    x, y = (8, 48) if size == SMALL else (16, 208)
    paint(x+4, y+91, 127, 179, 'e1e7ee')
    paint(x+133, y+70, 486 if size == SMALL else 590, 19, 'd5d9de')
    if inspector:
        paint(*inspector, 248, 24, '354e6b')
    if meter:
        paint(23, 397, 230, 33, 'e9eff3')
    return size, bytes(rgb), 'fixture'


class GuestFrames(unittest.TestCase):
    def setUp(self):
        opened = frame(SMALL, (383, 134))
        moved = frame(WIDE, (760, 428))
        self.frames = dict(fresh=frame(), show=opened, reopen=opened,
                           both=frame(SMALL, (383, 134), True), activated=opened,
                           closed=frame(), wideHidden=frame(WIDE),
                           wideShow=frame(WIDE, (760, 208)), wideMoved=moved,
                           wideRestored=moved, shrunk=opened)

    def test_complete(self):
        self.assertEqual(len(check(self.frames.__getitem__)), 11)

    def test_reject(self):
        for name, bad in [
            ('fresh', (SMALL, bytes(640*480*3), 'blank')),
            ('fresh', (SMALL, b'', 'truncated')),
            ('show', frame()), ('reopen', frame(WIDE)),
            ('both', self.frames['show']), ('activated', self.frames['both']),
            ('closed', self.frames['show']), ('wideHidden', self.frames['wideShow']),
            ('wideMoved', self.frames['wideShow']),
            ('wideRestored', frame(WIDE, (760, 429))),
            ('shrunk', frame(SMALL, (383, 190))),
        ]:
            with self.subTest(name=name), self.assertRaisesRegex(ValueError, name):
                check(dict(self.frames, **{name: bad}).__getitem__)


if __name__ == '__main__':
    unittest.main()
