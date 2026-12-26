"""Model journal rows without guest artwork or fonts."""
import unittest
from vault_guest import check


def frame(name, wrong_version=False):
    data = bytearray(640*480*3)

    def paint(x, y, w, h, color):
        for j in range(y, y+h):
            offset = 3*(640*j+x)
            data[offset:offset+3*w] = bytes.fromhex(color)*w

    count = dict(start=0, installed=1, reopen=1, restored=3).get(name, 2)
    pending = name == 'reopen'
    white, black = 'ffffff', '000000'
    paint(37, 128, 120, 18, '203042')
    paint(37, 130, 30 if pending else 35 if name == 'preview' else 24, 7, white)
    paint(24, 447, 4, 4, 'f5c587' if pending else '457568')
    paint(224, 203 if pending else 160, 20, 10, '476988')
    paint(225, 260, 50, 100, white)
    paint(306, 157, 90+count, 8, white)
    paint(24, 402, 320 + ('start', 'installed', 'reopen', 'recovered',
                               'older', 'preview', 'restored').index(name), 4, white)
    if name == 'preview':
        paint(50, 265, 50, 10, white)
    if count:
        paint(473, 157, 50 if count == 2 else 45, 8, white)
    paint(301, 203, 305, 78, 'eaf0f2')
    for i in range(count):
        y = 203 + i*26
        focus = i == int(name in ('older', 'preview'))
        paint(301, y, 305, 26, black if focus else white)
        entry = count-i
        version = 2 if entry == 2 or (wrong_version and entry == 3) else 1
        paint(309, y+5, 40+entry, 4, white if focus else black)
        paint(403, y+5, 38+version, 4, white if focus else black)
    return (640, 480), bytes(data), name


class Vault(unittest.TestCase):
    def test_journal(self):
        self.assertEqual(len(check(frame)), 7)

    def test_bad_restore(self):
        with self.assertRaisesRegex(ValueError, 'version'):
            check(lambda step: frame(step, wrong_version=True))

    def test_stale(self):
        for step, stale in [('reopen', 'installed'), ('older', 'recovered'),
                            ('preview', 'older'), ('restored', 'recovered')]:
            with self.subTest(step=step), self.assertRaises(ValueError):
                check(lambda name: frame(stale if name == step else name))


if __name__ == '__main__':
    unittest.main()
