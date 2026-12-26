"""Simulate local verification and list rejection without a guest."""
import unittest
from fetch_failure import check


def frame(name, stale=False, replaced=False, bad_count=False, bad_icon=False):
    data = bytearray(640*480*3)

    def paint(x, y, w, h, color):
        for j in range(y, y+h):
            offset = 3*(640*j+x)
            data[offset:offset+3*w] = bytes.fromhex(color)*w

    white = 'ffffff'
    clean = name in ('original', 'verified')
    paint(70, 95, 31 if clean else 34, 3, white)
    paint(165, 143, 49 if replaced else 50, 3, white)
    paint(436, 144, 4, 4, white)
    paint(140, 158, 470, 120, white)
    failed = name in ('mismatch', 'invalid')
    bar = 'b33e17' if failed else '197649' if name == 'verified' else 'd8dce2'
    category = 5 if failed else 3 if name == 'verified' else 0
    paint(120, 140+25*(5 if bad_count else category), 4, 8, white)
    paint(145, 142, 5 if bad_icon else 5+category, 6, white)
    paint(461, 148, 65, 4, bar)
    for y, group, colour in [(145, 'd8dce2', '51677b'), (220, '197649', '197649'),
                              (270, 'b33e17', 'b33e17')]:
        paint(20, y, 6, 6, colour if group == bar else '87929e')
    paint(541, 144, 35 if failed or stale else 30 if name == 'verified' else 28, 3, white)
    if name == 'mismatch':
        paint(19, 328, 366, 16, 'ffeed9')
    width = dict(mismatch=190, invalid=133, verified=70).get(name, 100)
    paint(20, 334, width, 5, white)
    return (640, 480), bytes(data), name


class LocalCheck(unittest.TestCase):
    def test_complete(self):
        self.assertEqual(len(check(frame)), 5)

    def test_partial_list(self):
        with self.assertRaisesRegex(ValueError, 'file and size'):
            check(lambda name: frame(name, replaced=name == 'invalid'))

    def test_stale_result(self):
        with self.assertRaisesRegex(ValueError, 'stale result'):
            check(lambda name: frame(name, stale=name == 'verified'))

    def test_stale_summary(self):
        with self.assertRaisesRegex(ValueError, 'changed'):
            check(lambda name: frame(name, bad_count=name == 'verified'))
        with self.assertRaisesRegex(ValueError, 'stale row icon'):
            check(lambda name: frame(name, bad_icon=name == 'verified'))

    def test_stale_frame(self):
        for step, stale in [('mismatch', 'changed'), ('invalid', 'mismatch'),
                            ('original', 'invalid'), ('verified', 'original')]:
            with self.subTest(step=step), self.assertRaises(ValueError):
                check(lambda name: frame(stale if name == step else name))


if __name__ == '__main__':
    unittest.main()
