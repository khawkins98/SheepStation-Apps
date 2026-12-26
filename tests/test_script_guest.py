"""Synthetic Rehearsal pages. Each character has a distinct pixel position."""
import unittest
from script_guest import check, schedule


def frame(index, last='Cue 24 at 690 seconds  "', run=1, stale=False, page=None):
    alphabet = sorted(set(''.join(schedule())))
    rgb = bytearray(640*480*3)

    def paint(x, y, w, h, color):
        for j in range(y, y+h):
            start = 3*(640*j+x)
            rgb[start:start+3*w] = bytes.fromhex(color)*w

    paint(308, 120, 60 if index else 45, 7, 'ffffff')
    paint(19, 137, 181, 20, '476988' if index else 'ffffff')
    paint(40, 142, 50, 5, 'ffffff')
    paint(19, 327, 197, 18, 'ffffff')
    paint(235, 215, 365, 115, '203042')
    paint(239, 188, 50+min(index, 1 if stale else 2), 5, 'addbc8')
    if index < 2:
        paint(242, 224, 220, 8, 'ffffff')
    else:
        paint(19, 327, 197, 18, '203042')
        paint(170, 331, 13, 5, 'addbc8')
        paint(24, 331, run, 5, 'ffffff')
        paint(233, 395, page or index, 5, 'ffffff')
        lines = schedule()
        lines[12] = last
        for row, line in enumerate(lines[(index-2)*6:(index-1)*6]):
            for col, char in enumerate(line):
                if char != ' ':
                    dy, dx = divmod(alphabet.index(char), 6)
                    paint(239+6*col+dx, 230+16*row+dy, 1, 1, 'ffffff')
    return (640, 480), bytes(rgb), 'fixture'


class Rehearsal(unittest.TestCase):
    def setUp(self):
        names = ('empty', 'target', 'page1', 'page2', 'page3')
        self.frames = {name: frame(i) for i, name in enumerate(names)}

    def test_schedule(self):
        self.assertEqual(len(check(self.frames.__getitem__)), 5)

    def test_stale_labels(self):
        for bad in (frame(3, stale=True), frame(3, page=2)):
            with self.assertRaises(ValueError):
                check(dict(self.frames, page2=bad).__getitem__)

    def test_wrong_time(self):
        self.frames['page3'] = frame(4, 'Cue 24 at 660 seconds  "')
        with self.assertRaisesRegex(ValueError, 'page3.png'):
            check(self.frames.__getitem__)

    def test_stale_page(self):
        self.frames['page2'] = self.frames['page1']
        with self.assertRaisesRegex(ValueError, 'page2.png'):
            check(self.frames.__getitem__)

    def test_rerun(self):
        self.frames['page2'] = frame(3, run=2)
        with self.assertRaisesRegex(ValueError, 'viewed run changed'):
            check(self.frames.__getitem__)

    def test_no_selection(self):
        self.frames['target'] = self.frames['empty']
        with self.assertRaisesRegex(ValueError, 'no target selected'):
            check(self.frames.__getitem__)


if __name__ == '__main__':
    unittest.main()
