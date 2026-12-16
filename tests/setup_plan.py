"""Install list boundaries before emitting C, independent of the cross compiler."""
from hashlib import sha256
from pathlib import Path
import struct
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1]/'tools'))
from setup_disc import row


def binary(name=b'SheepPkg'):
    h = bytearray(128)
    h[1] = len(name)
    h[2:2+len(name)] = name
    h[65:73] = b'APPLShP1'
    h[83:91] = struct.pack('>II', 3, 5)
    return bytes(h) + b'abc' + bytes(125) + b'icons'


class Plan(unittest.TestCase):
    def test_padding_is_not_payload(self):
        record = row('', 'SheepPkg', binary())
        self.assertIn('0x4150504c, 0x53685031, {3, 5}', record)
        for data in (b'abc', b'icons'):
            self.assertIn(sha256(data).hexdigest(), record)

    def test_forks_and_names(self):
        for name in ('', 'A'*32, 'Parent:File', 'With"Quote', '../Else', 'C\\D'):
            with self.assertRaises(ValueError):
                row('', name, binary(name.encode()))
        for folder, name, data in [('Other', 'SheepPkg', binary()),
                                  ('', 'Scout', binary()),
                                  ('', 'SheepPkg', binary()[:-1]),
                                  ('', 'SheepPkg', b'')]:
            with self.assertRaises(ValueError):
                row(folder, name, data)

    def test_only_resource_fork_changed(self):
        before = row('', 'SheepPkg', binary())
        after = row('', 'SheepPkg', binary()[:-1]+b'!')
        self.assertNotEqual(before, after)
        self.assertEqual(before.rsplit(',', 2)[0], after.rsplit(',', 2)[0])


if __name__ == '__main__':
    unittest.main()
