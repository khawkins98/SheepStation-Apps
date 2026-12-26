"""Synthetic source, file list and path labels for the Dispatch exercise."""
import unittest
from dispatch_guest import check


def frame(name, wrong_path=False):
    rgb = bytearray(640*480*3)

    def paint(x, y, w, h, color):
        for j in range(y, y+h):
            offset = 3*(640*j+x)
            rgb[offset:offset+3*w] = bytes.fromhex(color)*w

    white, black = 'ffffff', '000000'
    if name in ('original', 'suggest', 'cancel', 'refused'):
        paint(55, 125, 555, 285, white)
        paint(62, 132, 32, 3, black)
        paint(523, 423, 5, 5, '457568' if name == 'original' else 'a8583c')
        if name != 'original':
            paint(97, 132, 11, 4, black)
        if name == 'suggest':
            paint(180, 290, 217, 16, black)
            paint(181, 294, 110, 3, white)
        else:
            paint(18, 445, 180 if name == 'refused' else 110, 3, white)
    else:
        paint(230, 135, 320, 17, '203042')
        paint(23, 201, 560, 42, white)
        for x in (233, 382, 500):
            w = 12 if x == 233 and name in ('rescan', 'jump') else 7
            paint(x, 140, w, 1 if name == 'before' else 6,
                  'acdac7' if x == 500 else white)
        if name != 'before':
            paint(311, 210, 4, 5, black)
            paint(34, 210, 54, 2, black)
        if name in ('rescan', 'jump'):
            selected = name == 'jump'
            paint(23, 222, 560, 21, black if selected else 'eaf0f2')
            paint(311, 231, 4, 5, white if selected else black)
            paint(34, 231, 54, 2, white if selected else black)
            paint(95, 231, 25, 3, white if selected else black)
            paint(500, 231, 30, 4, white if selected else '923c29')
            if selected:
                paint(23, 443, 54, 2, white)
                if not wrong_path:
                    paint(84, 443, 25, 3, white)
    return (640, 480), bytes(rgb), name


class Dispatch(unittest.TestCase):
    def test_round_trip(self):
        self.assertEqual(check(frame)['jump'], 'jump')

    def test_wrong_path(self):
        with self.assertRaisesRegex(ValueError, 'matching path'):
            check(lambda name: frame(name, wrong_path=True))

    def test_stale(self):
        for step, stale in [('suggest', 'cancel'), ('cancel', 'original'),
                            ('refused', 'cancel'), ('baseline', 'before'),
                            ('rescan', 'baseline'), ('jump', 'rescan')]:
            with self.subTest(step=step), self.assertRaises(ValueError):
                check(lambda name: frame(stale if name == step else name))


if __name__ == '__main__':
    unittest.main()
