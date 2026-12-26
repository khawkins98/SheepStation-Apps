"""Model packing and restoring a file with two forks."""
import unittest
from archive_guest import check


def frame(name, changed=False, stale=False):
    data = bytearray(640*480*3)

    def paint(x, y, w, h, color):
        for j in range(y, y+h):
            offset = 3*(640*j+x)
            data[offset:offset+3*w] = bytes.fromhex(color)*w

    white, black = 'ffffff', '000000'
    width = dict(packed=255, verified=170, unpacked=225, collision=260).get(name, 205)
    paint(29, 110, 510, 16, '203042')
    paint(29, 112, width, 4, white)
    paint(74, 134, 45 if name == 'copy' else 70, 5, white)
    if name in ('unpacked', 'collision', 'copy'):
        paint(367, 134, 45, 5, white)
    selected = name in ('source', 'copy')
    paint(30, 176, 550, 19, black if selected else white)
    ink = white if selected else black
    paint(43, 180, 50, 3, ink)
    paint(320, 180, 42, 3, ink)
    paint(460, 180, 25 if changed else 24, 3, ink)
    if name == 'copy':
        paint(43, 196, 500, 17, white)
    elif not selected:
        paint(43, 200, 74, 3, white)
        marks = dict(packed=25, verified=30, unpacked=35, collision=0)
        paint(515, 201, marks['packed' if stale else name], 3, white)
    return (640, 480), bytes(data), name


class Archive(unittest.TestCase):
    def test_round_trip(self):
        self.assertEqual(len(check(frame)), 6)

    def test_restored_size(self):
        with self.assertRaisesRegex(ValueError, 'sizes changed'):
            check(lambda name: frame(name, changed=name == 'copy'))

    def test_stale_action(self):
        with self.assertRaisesRegex(ValueError, 'stale last action'):
            check(lambda name: frame(name, stale=name == 'verified'))

    def test_repeated_restore(self):
        with self.assertRaisesRegex(ValueError, 'collision'):
            check(lambda name: frame('unpacked' if name == 'collision' else name))


if __name__ == '__main__':
    unittest.main()
