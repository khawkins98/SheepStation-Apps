"""Verify SheepKitRust and RustAbiProbe forks, types, creators, receipt, and tamper rejection."""
from __future__ import annotations

import argparse
import binascii
import hashlib
import json
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
from disc import wrap
from first_app import verify
from hybrid.rsrc import ResourceEntry, build_macbinary, build_resource_fork
from macbinary import prepare
from verify import inspect_app

APPS = (
    ("SheepKitRust", b"SkR1"),
    ("RustAbiProbe", b"RaP1"),
)


def _assert_rejects_mutations(image: bytes, binary: bytes, name: str, creator: bytes) -> None:
    verify(image, binary, name, creator)

    length = int.from_bytes(binary[83:87], "big")
    res_offset = 128 + ((length + 127) // 128) * 128
    for fork, offset in (("data", 128 + length - 1), ("resource", res_offset)):
        changed = bytearray(binary)
        changed[offset] ^= 1
        try:
            verify(image, bytes(changed), name, creator)
        except ValueError as error:
            if "fork mismatch" not in str(error):
                raise
            print(f"[{name}] Rejected changed {fork} fork")
        else:
            raise AssertionError(f"[{name}] Accepted a different {fork} fork")

    bad_creator = bytearray(binary)
    bad_creator[69:73] = b"XXXX"
    bad_creator[124:126] = binascii.crc_hqx(bad_creator[:124], 0).to_bytes(2, "big")
    try:
        verify(image, bytes(bad_creator), name, creator)
    except ValueError as error:
        if "invalid" not in str(error):
            raise
        print(f"[{name}] Rejected wrong creator")
    else:
        raise AssertionError(f"[{name}] Accepted wrong creator")


def run_synthetic() -> None:
    for name, creator in APPS:
        pef = b"Joy!peffpwpc" + bytes(((i * 19 + creator[0]) & 0xFF) for i in range(512))
        rsrc = build_resource_fork([
            ResourceEntry(b"SIZE", -1, 0, None, struct.pack(">HII", 0x4000, 8 << 20, 6 << 20)),
            ResourceEntry(b"cfrg", 0, 0, None, b"\x00" * 44),
        ])
        raw = build_macbinary(
            None,
            name=name,
            ftype=b"APPL",
            fcreator=creator,
            data_fork=pef,
            rsrc_fork=rsrc,
        )
        prepared = prepare(raw, name)
        with tempfile.TemporaryDirectory() as tmp:
            work = Path(tmp)
            env = dict(os.environ, HOME=tmp)
            app = work / f"{name}.bin"
            app.write_bytes(prepared)
            disk = work / f"{name}.dsk"
            with disk.open("xb") as f:
                f.truncate(4 * 1024 * 1024)
            subprocess.run(["hformat", "-l", f"{name} Demo", disk], env=env, check=True,
                           stdout=subprocess.DEVNULL)
            try:
                subprocess.run(["hcopy", "-m", app, f":{name}"], env=env, check=True)
            finally:
                subprocess.run(["humount"], env=env, check=True)
            image = wrap(disk.read_bytes(), f"{name} Demo")
        _assert_rejects_mutations(image, prepared, name, creator)
    print("Synthetic SheepKitRust + RustAbiProbe fork checks passed")


def run_built() -> None:
    receipt_path = ROOT / "out/rust-abi/build-receipt.json"
    if not receipt_path.is_file():
        raise FileNotFoundError(f"Missing build receipt: {receipt_path}")
    receipt = json.loads(receipt_path.read_text(encoding="utf-8"))
    applications = receipt.get("applications", {})

    for name, creator in APPS:
        binary = (ROOT / f"build/rust-abi/{name}.bin").read_bytes()
        image = (ROOT / f"out/rust-abi/{name}.dsk").read_bytes()
        _assert_rejects_mutations(image, binary, name, creator)

        expected_app = inspect_app(binary, name, creator)
        rec = applications.get(name, {})
        app = rec.get("application", {})
        if app != expected_app:
            raise AssertionError(f"[{name}] Receipt application mismatch: expected {expected_app}, got {app}")

        length = int.from_bytes(binary[83:87], "big")
        rsrc_len = int.from_bytes(binary[87:91], "big")
        res_offset = 128 + ((length + 127) // 128) * 128
        data_sha = hashlib.sha256(binary[128 : 128 + length]).hexdigest()
        rsrc_sha = hashlib.sha256(binary[res_offset : res_offset + rsrc_len]).hexdigest()
        if app.get("data") != data_sha or app.get("resource") != rsrc_sha:
            raise AssertionError(f"[{name}] Receipt fork digest mismatch vs MacBinary")
        if rec.get("dsk_sha256") != hashlib.sha256(image).hexdigest():
            raise AssertionError(f"[{name}] Receipt dsk_sha256 mismatch")
    print("Built SheepKitRust + RustAbiProbe fork and receipt checks passed")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--synthetic", action="store_true", help="Run only synthetic fork checks")
    args = parser.parse_args()
    if args.synthetic:
        run_synthetic()
    else:
        run_built()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
