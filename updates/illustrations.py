"""Compile the pinned, fixed-size Discover strips for the PowerPC build."""
from hashlib import sha256
import os
from pathlib import Path
import sys

PIN = "8dd0063723729d000989af733dc75bee117c5ace2faa85bd5ca3324753c7677f"
DEFAULT = Path(__file__).resolve().parents[2] / "Assets/previews"


def compile_tabs(output):
    source = Path(os.environ.get("SHEEP_PREVIEWS", DEFAULT)) / "collections.rgb"
    if not source.is_file() or source.stat().st_size != 82 * 37 * 5 * 3:
        raise ValueError(f"Materialize the pinned Git LFS artwork at {source}")
    rgb = source.read_bytes()
    if sha256(rgb).hexdigest() != PIN:
        raise ValueError("Unexpected Discover artwork revision")
    words = [(r >> 3) << 10 | (g >> 3) << 5 | b >> 3
             for r, g, b in zip(rgb[0::3], rgb[1::3], rgb[2::3])]
    lines = ["static const unsigned short scenes[]={"]
    for i in range(0, len(words), 16):
        lines.append(",".join(map(str, words[i:i+16])) + ",")
    lines.append("};\n")
    header = "\n".join(lines)
    if not output.exists() or output.read_text() != header:
        output.write_text(header)


if __name__ == "__main__":
    compile_tabs(Path(sys.argv[1]))
