"""Synthetic worksheet cells without a font or guest captures."""
import unittest
from shell_guest import check, LINES


def frame(count, dark=False, ready=False, replace=None):
    data = bytearray(640*480*3)

    def paint(x, y, w, h, color):
        for j in range(y, y+h):
            offset = 3*(640*j+x)
            data[offset:offset+3*w] = bytes.fromhex(color)*w

    paper, band = ('101c23', '263e48') if dark else ('ffffff', 'e5f2ee')
    paint(77, 127, 525, 16*16, paper)
    paint(70, 105, 50 if count > 2 else 32, 4, 'ffffff')
    home = 'Disk:Desktop Folder:Applications:'
    lines = LINES[:count]
    lines[1] = home
    if count >= 4:
        lines[3] = home + 'Cues:'
    if replace:
        lines[replace[0]] = replace[1]
    for row, line in enumerate(lines):
        if row in (0, 2, 4, 9):
            paint(77, 127+row*16, 525, 16, band)
        for col, char in enumerate(line):
            if char != ' ':
                dy, dx = divmod(ord(char)-32, 7)
                paint(77+7*col+dx, 127+16*row+dy, 1, 1, '172139')
    if ready:
        paint(383, 152, 56, 19, '476988')
    return (640, 480), bytes(data), 'fixture'


class Worksheet(unittest.TestCase):
    def setUp(self):
        self.frames = dict(ready=frame(2, ready=True), closed=frame(2), folder=frame(4),
                           forks=frame(9), details=frame(13), dark=frame(13, dark=True))

    def test_listing(self):
        self.assertEqual(len(check(self.frames.__getitem__)), 6)

    def test_wrong_state(self):
        for name, bad in [('closed', self.frames['ready']), ('forks', self.frames['folder']),
                          ('dark', self.frames['details']), ('folder', frame(4, replace=(3, 'Cues:'))),
                          ('forks', frame(9, replace=(7, LINES[6]))),
                          ('details', frame(13, replace=(12, LINES[12].replace('0', '1'))))]:
            with self.subTest(name=name), self.assertRaisesRegex(ValueError, name+'.png'):
                check(dict(self.frames, **{name: bad}).__getitem__)


if __name__ == '__main__':
    unittest.main()
