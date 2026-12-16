"""Only synthetic bytes are used here. No emulator or Docker required."""
import binascii
from pathlib import Path
import struct
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1]/'tools'))
from warm import compare, describe, exchange


def build(name='A', data=b'a', resource=b'b'):
    header = bytearray(128)
    header[1] = len(name)
    header[2:2+len(name)] = name.encode()
    header[65:73] = b'APPLDemo'
    code = b'Joy!peffpwpc' + data
    struct.pack_into('>II', header, 83, len(code), len(resource))
    struct.pack_into('>H', header, 124, binascii.crc_hqx(header[:124], 0))
    return header + code + bytes(-len(code)%128) + resource


class Warm(unittest.TestCase):
    def test_compare(self):
        expected = describe(build())
        self.assertEqual(compare(expected, describe(build('Retro68App'))), [])
        self.assertEqual(compare(expected, describe(build(resource=b'c'))), ['resource'])
        self.assertEqual(compare(expected, describe(build(data=b'x'))), ['data'])

    def test_invalid(self):
        for bad in (b'', build()[:-1], build(resource=b''), build()[:124]+bytes(4)):
            with self.assertRaises(ValueError):
                describe(bad)

    def test_busy(self):
        with tempfile.TemporaryDirectory() as work:
            folder = Path(work)
            with exchange(folder):
                with self.assertRaises(FileExistsError), exchange(folder):
                    self.fail('second writer')
            pending = folder/'in_channel'
            pending.write_bytes(b'pending')
            with self.assertRaises(ValueError), exchange(folder):
                self.fail('unconsumed channel')
            self.assertEqual(pending.read_bytes(), b'pending')
            self.assertFalse((folder/'.sheep-warm').exists())


if __name__ == '__main__':
    unittest.main()
