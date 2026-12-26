"""Check the evidence rules independently of the HFS+ reader."""
from hashlib import sha256
import struct
import unittest

from recovery_forks import compare, digest, package_files


class Recovery(unittest.TestCase):
    def setUp(self):
        head = bytearray(96)
        head[:21] = b'SHEEP001\x0cSheepMonitor'
        head[40:48] = b'APPLMnL1'
        struct.pack_into('>III', head, 60, 4, 3, 2)
        payload = bytes(head) + b'datamap'
        self.package = payload + sha256(payload).digest()
        self.expected = package_files(self.package, 2)
        self.app = {'type': 'APPL', 'creator': 'MnL1', 'flags': '0100',
                    'dataFork': {'sha256': digest(b'data')},
                    'resourceFork': {'sha256': digest(b'map')}}

    def test_receipt_and_finder_initialization(self):
        text = ('SheepPkg 1\rApplication SheepMonitor\rVersion 2\rSHA256 '
                + self.package[-32:].hex() + '\rHeader ' + self.package[:96].hex() + '\r')
        receipt = {'type': 'TEXT', 'creator': 'ttxt', 'flags': '0000',
                   'dataFork': {'sha256': digest(text.encode())},
                   'resourceFork': {'sha256': digest(b'')}}
        compare(self.expected, {'SheepMonitor': self.app, 'SheepPkg Receipt': receipt})

    def test_swapped_or_damaged_release(self):
        with self.assertRaises(ValueError):
            package_files(self.package, 1)
        with self.assertRaises(ValueError):
            package_files(self.package[:-1], 2)

    def test_changed_fork_or_metadata(self):
        for key, value in [('flags', '0200'), ('creator', 'TEST'), ('type', 'TEXT'),
                           ('dataFork', {'sha256': digest(b'Data')}),
                           ('resourceFork', {'sha256': digest(b'Map')})]:
            with self.subTest(key=key), self.assertRaises(ValueError):
                compare(self.expected, {'SheepMonitor': {**self.app, key: value}})


if __name__ == '__main__':
    unittest.main()
