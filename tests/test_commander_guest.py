"""Synthetic two-pane checks without a guest or Pillow."""
import unittest
from commander_guest import check


def frame(step, stale=False, bad_size=False, wrong_peer=False):
    data = bytearray(640*480*3)

    def paint(x, y, w, h, color):
        for j in range(y, y+h):
            offset = 3*(640*j+x)
            data[offset:offset+3*w] = bytes.fromhex(color)*w

    white, sky, sage = 'ffffff', '476988', '457568'
    reverse = step not in ('only', 'copied')
    paint(55, 80, 46 if reverse else 40, 4, white)
    paint(20, 150, 584, 240, white)
    for right, x, y in [(False, 20, 150), (True, 324, 184)]:
        active = right == reverse
        paint(x, 105, 280, 24, sky if active else '203042')
        if right and step == 'only':
            continue
        if active:
            paint(x, y, 280, 17, '000000')
        elif not wrong_peer:
            paint(x, y, 3, 17, sky)
        ink = white if active else '172139'
        paint(x+24, y+5, 35, 3, ink)
        paint(x+112, y+5, 36, 3, ink)
        paint(x+186, y+5, 21 if bad_size and right else 20, 3, ink)
        sizes = step == 'sizes' and not stale
        width = 17 if step == 'only' else 20 if sizes else 30
        paint(x+228, y+5, width, 3, white if active else '434956' if sizes else sage)
    if step in ('verified', 'comparison'):
        paint(20, 443, 100, 4, white)
    if step == 'comparison':
        paint(550, 265, 75, 110, white)
        paint(551, 270, 55, 3, '172139')
        paint(551, 312, 55, 3, '172139')
        paint(551, 353, 35, 2, '172139')
        for x in (408, 519):
            paint(x, 298, 101, 6, sky)
            paint(x, 340, 101, 6, sage)
    return (640, 480), bytes(data), step


class Commander(unittest.TestCase):
    def test_round_trip(self):
        self.assertEqual(len(check(frame)), 6)

    def test_bad_frame(self):
        for step, bad in [('sizes', frame('sizes', stale=True)),
                          ('copied', frame('copied', bad_size=True)),
                          ('reverse', frame('reverse', wrong_peer=True)),
                          ('verified', frame('reverse')),
                          ('comparison', frame('verified'))]:
            with self.subTest(step=step), self.assertRaises(ValueError):
                check(lambda name: bad if name == step else frame(name))


if __name__ == '__main__':
    unittest.main()
