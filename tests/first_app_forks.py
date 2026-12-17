"""Check the tutorial disc against the build, then vary each fork independently."""
from pathlib import Path
import sys

root = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(root / "tools"))
from first_app import NAME, verify


binary = (root / f"build/first-app/{NAME}.bin").read_bytes()
image = (root / f"out/first-app/{NAME}.dsk").read_bytes()
verify(image, binary)

# MacBinary pads the data fork to a 128-byte boundary. Change payload
# bytes past the PEF signature so a header check alone cannot pass this test.
length = int.from_bytes(binary[83:87], "big")
for fork, offset in (("data", 128 + length - 1), ("resource", 128 + (length + 127) // 128 * 128)):
    changed = bytearray(binary)
    changed[offset] ^= 1
    try:
        verify(image, changed)
    except ValueError as error:
        if "fork mismatch" not in str(error):
            raise
        print("Rejected changed", fork, "fork")
    else:
        raise AssertionError(f"Accepted a different {fork} fork")
