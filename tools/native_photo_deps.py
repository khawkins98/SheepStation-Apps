"""Populate the isolated NativePhoto build directory with verified stb headers."""
from hashlib import sha256
from pathlib import Path
from tempfile import NamedTemporaryFile
from urllib.request import urlopen

REVISION = "21866938dc8288aec83f31bb02e655a0d3847cd7"
HEADERS = {
    "stb_image.h": "dfc2aadda6295f67f677587773f25e5bf8c8ad427ed0db7c518525c91e72e020",
    "stb_image_write.h": "5d89edc8bffd848f3e138b2a1dbec67aadbed591894bde16ade7c83dc233af9b",
}


def main():
    directory = Path(__file__).resolve().parents[1] / "build/native-photo/stb"
    directory.mkdir(parents=True, exist_ok=True)
    for name, digest in HEADERS.items():
        dest = directory / name
        if dest.exists() and sha256(dest.read_bytes()).hexdigest() == digest:
            continue
        url = f"https://raw.githubusercontent.com/nothings/stb/{REVISION}/{name}"
        with urlopen(url, timeout=30) as response:
            data = response.read(1024 * 1024)
        if sha256(data).hexdigest() != digest:
            raise ValueError(f"Unexpected digest for {name}")
        with NamedTemporaryFile(dir=directory, delete=False) as tmp:
            tmp.write(data)
        Path(tmp.name).replace(dest)


if __name__ == "__main__":
    main()
