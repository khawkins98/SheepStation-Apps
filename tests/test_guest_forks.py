"""Exercise the selected catalog record and fork checks without guest assets."""
import hashlib
from types import SimpleNamespace
import unittest

from guest_forks import inspect


class GuestForks(unittest.TestCase):
    def setUp(self):
        record = bytearray(258)
        record[0:2] = b'\0\x08'
        record[58:68] = b'APPLMnL1\x20\0'
        self.item = dict(type='file', path='/Test', recordSpan=SimpleNamespace(raw=record))
        for key, block, size in [('dataFork', 2, 4), ('resourceFork', 4, 3)]:
            self.item[key] = dict(size=size, totalBlocks=1, extentCoverage='full',
                                  primaryExtentBlocks=1, extents=[[block, 1]])
        volume = SimpleNamespace(read_fork=lambda block, name: {2: b'data', 4: b'map'}[block])
        self.endpoint = {'_catalogRawInventory': [self.item], '_volume': volume}
        self.disk = SimpleNamespace(be16=lambda data, i: int.from_bytes(data[i:i+2], 'big'),
                                    Extent=lambda block, count: block,
                                    Fork=lambda size, blocks, extents: extents[0])

    def test_identity(self):
        result = inspect(self.endpoint, '/Test', self.disk)
        self.assertEqual((result['type'], result['creator'], result['flags']),
                         ('APPL', 'MnL1', '2000'))
        for key, content in [('dataFork', b'data'), ('resourceFork', b'map')]:
            self.assertEqual(result[key]['sha256'], hashlib.sha256(content).hexdigest())

    def test_exact_name(self):
        with self.assertRaisesRegex(ValueError, 'Expected one'):
            inspect(self.endpoint, '/test', self.disk)
        self.endpoint['_catalogRawInventory'].append(self.item)
        with self.assertRaisesRegex(ValueError, 'Expected one'):
            inspect(self.endpoint, '/Test', self.disk)

    def test_incomplete(self):
        self.item['dataFork']['primaryExtentBlocks'] = 0
        with self.assertRaisesRegex(ValueError, 'primary extents'):
            inspect(self.endpoint, '/Test', self.disk)

    def test_short(self):
        self.item['resourceFork']['size'] += 1
        with self.assertRaisesRegex(ValueError, 'Short read'):
            inspect(self.endpoint, '/Test', self.disk)


if __name__ == '__main__':
    unittest.main()
