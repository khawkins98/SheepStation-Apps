"""Synthetic CueSheet display transitions without guest assets."""
import unittest
from cue_guest import check


def frame(opened, state, *, stale=False, wrong_live=False, progress=True):
    rgb = bytearray(640 * 480 * 3)

    def paint(x, y, w, h, color):
        for j in range(y, y+h):
            offset = 3 * (640*j+x)
            rgb[offset:offset+3*w] = bytes.fromhex(color) * w

    paint(20, 60, 600, 70, '203042')
    number_width = 59 if state == 'armed' or stale else 61
    if opened:
        paint(380, 193, 240, 74, '203042')
        if state == 'playing':
            paint(386, 198, 35, 4, 'addbc8')
        else:
            paint(386, 198, number_width, 4, 'f5c587')
    paint(30, 68, number_width, 4, 'f5c587')
    paint(30, 86, 52 if state == 'armed' or stale else 95, 6, 'ffffff')
    paint(332, 68, 35 if state == 'playing' else 50, 4, 'addbc8')
    if state == 'playing':
        paint(332, 85, 95 if wrong_live else 52, 6, 'ffffff')
        if progress:
            paint(332, 114, 40, 1, 'addbc8')
            paint(372, 102, 1, 25, 'ffffff')
            paint(373, 114, 245, 1, '476988')
    return (640, 480), bytes(rgb), 'synthetic'


class CueTest(unittest.TestCase):
    def setUp(self):
        self.frames = {prefix+state: frame(bool(prefix), state)
                       for prefix in ('open-', '') for state in ('armed', 'playing', 'stopped')}

    def test_complete(self):
        self.assertEqual(len(check(self.frames.__getitem__)), 6)

    def test_hold(self):
        self.frames['open-playing'] = frame(True, 'playing', stale=True)
        with self.assertRaisesRegex(ValueError, 'did not advance'):
            check(self.frames.__getitem__)

    def test_live_follows_selection(self):
        self.frames['playing'] = frame(False, 'playing', wrong_live=True)
        with self.assertRaisesRegex(ValueError, 'first cue changed'):
            check(self.frames.__getitem__)

    def test_still_playing(self):
        self.frames['stopped'] = self.frames['playing']
        with self.assertRaisesRegex(ValueError, 'stopped.png'):
            check(self.frames.__getitem__)

    def test_no_progress(self):
        self.frames['playing'] = frame(False, 'playing', progress=False)
        with self.assertRaisesRegex(ValueError, 'progress'):
            check(self.frames.__getitem__)

    def test_monitor_left_open(self):
        self.frames['armed'] = self.frames['open-armed']
        with self.assertRaisesRegex(ValueError, 'Stage Monitor'):
            check(self.frames.__getitem__)


if __name__ == '__main__':
    unittest.main()
