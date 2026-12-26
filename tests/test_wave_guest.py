"""Synthetic Counterpoint frames, independent of the guest and Pillow."""
import unittest
from wave_guest import BARS, MASKS, check


def frame(cs, lamp='96bfd8', cue=80, playlist=False, levels=False, position=None, stopped=False):
    data = bytearray(640 * 480 * 3)

    def paint(x, y, color, width=1):
        p = 3 * (640*(94+y) + 9+x)
        data[p:p+width*3] = bytes.fromhex(color) * width

    if playlist:
        for y in range(20):
            paint(406, y, 'd5d9de', 216)
    if levels:
        for y in range(150):
            paint(406, y+80, '203042', 216)
    for y in range(220, 236):
        paint(31, y, 'dddddd', 100)
    for y in range(224, 227):
        paint(35, y, '000000', 40 if stopped else 70)
    paint(17, 226, lamp)
    for x, digit in zip((25, 41, 62, 78), '%04d' % cs):
        for bit, (dx, dy) in enumerate(BARS):
            paint(x+dx, 53+dy, 'baffdd' if MASKS[int(digit)] & (1 << bit) else '263e42')
    for y, color in [(96, 'addbc8'), (128, 'f5c587')]:
        paint(40, y, color, 320)
        paint(40, y, '78838c', cue)
        paint(40+cue, y, 'f5c587')
        paint(40+(cs*4//5 if position is None else position), y, 'ffffff')
    return (640, 480), bytes(data), 'fixture'


class WaveFrames(unittest.TestCase):
    def setUp(self):
        self.frames = dict(playlist=frame(0, cue=0, playlist=True), ready=frame(0, cue=0),
                           cue=frame(100), play=frame(150, '457568'),
                           pause=frame(180, 'f5c587'), resume=frame(230, '457568'),
                           stop=frame(100, stopped=True))

    def test_positions(self):
        self.assertEqual(check(self.frames.__getitem__)['pause']['column'], 144)

    def test_bad_capture(self):
        for name, bad in [('stop', self.frames['cue']), ('cue', self.frames['stop']),
                          ('ready', self.frames['playlist']), ('stop', frame(100, levels=True)),
                          ('pause', frame(180, '457568')), ('resume', self.frames['play']),
                          ('stop', frame(0, cue=0)), ('cue', frame(100, position=85)),
                          ('play', frame(150, '457568', cue=90))]:
            with self.subTest(name=name), self.assertRaises(ValueError):
                check(dict(self.frames, **{name: bad}).__getitem__)


if __name__ == '__main__':
    unittest.main()
