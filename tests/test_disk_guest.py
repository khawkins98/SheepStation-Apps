"""SheepDisk outline geometry with synthetic labels and no guest assets."""
import unittest
from disk_guest import check


def frame(selected='sample', mode='both', inspector=False, by_name=False, tied=False):
    rgb = bytearray(640 * 480 * 3)

    def paint(x, y, w, h, color):
        for j in range(y, y+h):
            offset = 3 * (640*j+x)
            rgb[offset:offset+3*w] = bytes.fromhex(color) * w

    def label(x, y, width, color='172139'):
        paint(x, y+6, width, 5, color)

    paint(209, 132, 164, 16, 'e1e1e1' if by_name else 'b7cfe8')
    label(215, 132, {'both': 48, 'data': 40, 'resource': 65}[mode])
    order = ('sample', 'disk') if by_name or mode == 'resource' else ('disk', 'sample')
    for index, item in enumerate(order):
        y = 149 + index*20
        bg = 'eff4fa' if index else 'ffffff'
        paint(24, y, 576, 20, '336699' if item == selected else bg)
        disk = item == 'disk'
        label(62, y, 52 if disk else 40)
        label(390, y, 18 if mode == 'both' else (20 if not index else 12))
        label(450, y, 35 if disk else 22)
        label(541, y, 22 if disk else (35 if tied else 34))
        if mode == 'both':
            blue = 148 if disk else 4
            paint(215, y+5, blue, 6, '487cc5')
            paint(215+blue, y+5, 152-blue, 6, 'd97128')
        else:
            paint(215, y+5, 4 if index else 152, 6, '487cc5' if mode == 'data' else 'd97128')
    if inspector:
        paint(487, 110, 144, 344, 'ffffff')
        paint(487, 110, 144, 29, '203042')
        label(517, 110, 40 if selected == 'sample' else 52, 'ffffff')
        data = 3 if selected == 'sample' else 119
        paint(498, 351, data, 9, '33569c')
        paint(498, 399, 122-data, 9, 'ad4821')
    return (640, 480), bytes(rgb), 'fixture'


class DiskFrames(unittest.TestCase):
    def setUp(self):
        self.frames = dict(preview=frame(None, inspector=True), disk=frame('disk', inspector=True),
                           sample=frame(inspector=True), closed=frame(), data=frame(mode='data'),
                           resource=frame(mode='resource'), both=frame(), name=frame(by_name=True),
                           size=frame(), relaunch=frame(None))

    def test_complete(self):
        self.assertEqual(len(check(self.frames.__getitem__)), 10)

    def test_stale_heading(self):
        size, rgb, digest = self.frames['resource']
        stale = bytearray(rgb)
        start, end = 132*640*3, 148*640*3
        stale[start:end] = self.frames['data'][1][start:end]
        self.frames['resource'] = size, bytes(stale), digest
        with self.assertRaisesRegex(ValueError, 'resource.png: unchanged fork heading'):
            check(self.frames.__getitem__)

    def test_stale_inspector(self):
        size, rgb, digest = self.frames['sample']
        stale = bytearray(rgb)
        for y in range(110, 139):
            start = 3 * (y*640 + 487)
            stale[start:start+432] = self.frames['disk'][1][start:start+432]
        self.frames['sample'] = size, bytes(stale), digest
        with self.assertRaisesRegex(ValueError, 'sample.png: stale inspector title'):
            check(self.frames.__getitem__)

    def test_reject(self):
        for name, bad in [
            ('preview', ((640, 480), b'', 'truncated')),
            ('disk', self.frames['preview']),
            ('sample', self.frames['closed']),
            ('closed', self.frames['sample']),
            ('closed', frame(tied=True)),
            ('data', frame()), ('resource', frame('disk', mode='resource')),
            ('name', frame()), ('size', frame(by_name=True)),
            ('relaunch', self.frames['preview']),
        ]:
            with self.subTest(name=name), self.assertRaisesRegex(ValueError, name):
                check(dict(self.frames, **{name: bad}).__getitem__)


if __name__ == '__main__':
    unittest.main()
