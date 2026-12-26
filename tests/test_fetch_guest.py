"""Synthetic painted areas only. No Pillow or guest required."""
import unittest
from fetch_guest import check, SMALL, WIDE


def frame(size=SMALL, inspector=None, meter=False, *, prompt=True, body=True, noise=False):
    width, height = size
    rgb = bytearray(width * height * 3)

    def paint(x, y, w, h, color):
        for row in range(y, y+h):
            i = 3 * (row * width + x)
            rgb[i:i+3*w] = bytes.fromhex(color) * w

    x, y = (8, 48) if size == SMALL else (16, 208)
    paint(x+4, y+91, 127, 179, 'e1e7ee')
    paint(x+133, y+70, 486 if size == SMALL else 590, 19, 'd5d9de')
    if noise:
        paint(1, 1, 1, 1, '354e6b')
        paint(2, 1, 1, 1, 'e9eff3')
    if prompt:
        paint(x+157, y+119, 90, 5, '172139')
    if inspector:
        if body:
            paint(inspector[0], inspector[1]+24, 248, 230, 'ffffff')
            paint(inspector[0]+10, inspector[1]+40, 100, 3, '172139')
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

    def test_edge_and_stray_pixels(self):
        edge = frame(WIDE, (768, 490), noise=True)
        self.frames.update(fresh=frame(noise=True), wideMoved=edge, wideRestored=edge)
        check(self.frames.__getitem__)

    def test_obstructed_meter(self):
        # A floating reminder left the top two rows of the graph visible.
        size, rgb, digest = self.frames['both']
        start = 399 * size[0] * 3
        covered = rgb[:start] + bytes.fromhex('eeeeaa') * (len(rgb[start:]) // 3)
        self.frames['both'] = size, covered, digest
        with self.assertRaisesRegex(ValueError, 'both.png: partial or misplaced Rate Meter'):
            check(self.frames.__getitem__)

    def test_reject(self):
        for name, bad in [
            ('fresh', (SMALL, bytes(640*480*3), 'blank')),
            ('fresh', (SMALL, b'', 'truncated')),
            ('fresh', frame(prompt=False)),
            ('show', frame(SMALL, (383, 134), body=False)),
            ('wideMoved', frame(WIDE, (769, 490))),
            ('wideMoved', frame(WIDE, (768, 491))),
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
