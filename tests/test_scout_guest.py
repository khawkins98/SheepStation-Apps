"""Generate compact Scout rows and controls without guest assets."""
import unittest
from scout_guest import check


def frame(name, *, covered=False, stale=False):
    data = bytearray(640*480*3)

    def paint(x, y, w, h, color):
        for j in range(y, y+h):
            offset = 3*(640*j+x)
            data[offset:offset+3*w] = bytes.fromhex(color)*w

    white, black = 'ffffff', '000000'
    empty = name == 'empty'
    second = name in ('second', 'verified')
    channel = 0 if name == 'matches' else 1 if empty else 2
    paint(18+151*channel, 104, 148, 44, '476988')
    paint(130, 160, 250, 18, white)
    paint(131, 165, 25, 4, black)
    for i in range(8):
        y = 210+20*i
        active = not empty and i == second
        paint(20, y, 584, 20, black if active else 'eff4fa' if i%2 else white)
        if i < 2 and not empty:
            color = white if active else black
            paint(47, y+5, 65-5*i, 4, color)
            paint(300, y+5, 30, 3, color)
            paint(460, y+5, 40-i, 3, color)
    paint(20, 381, 580, 45, 'eaf0f2')
    if covered:
        paint(400, 250, 200, 100, 'cccccc')
    if empty:
        paint(260, 275, 110, 4, black)
    else:
        delta = 0 if stale else int(second)
        paint(63, 388, 65-delta, 5, black)
        paint(440, 388, 35-delta, 4, black)
    paint(130, 445, 132 if name == 'verified' else 190, 2, white)
    return (640, 480), bytes(data), name


class Scout(unittest.TestCase):
    def test_search(self):
        self.assertEqual(len(check(frame)), 5)

    def test_stale(self):
        for target, wrong in [('matches', 'apps'), ('empty', 'matches'), ('apps', 'empty'),
                              ('second', 'apps'), ('verified', 'second')]:
            with self.subTest(target=target), self.assertRaises(ValueError):
                check(lambda name: frame(wrong if name == target else name))

    def test_covered(self):
        with self.assertRaisesRegex(ValueError, 'covered row'):
            check(lambda name: frame(name, covered=True))

    def test_stale_details(self):
        with self.assertRaisesRegex(ValueError, 'stale selection'):
            check(lambda name: frame(name, stale=True))


if __name__ == '__main__':
    unittest.main()
