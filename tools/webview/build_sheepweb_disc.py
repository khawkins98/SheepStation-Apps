"""Build and verify a wrapped classic HFS disc containing SheepWeb."""
from __future__ import annotations

import argparse
import binascii
from dataclasses import dataclass
import hashlib
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
if str(ROOT) not in sys.path:
    sys.path.insert(0, str(ROOT))
_TOOLS_DIR = str(ROOT / "tools")
if _TOOLS_DIR not in sys.path:
    sys.path.insert(0, _TOOLS_DIR)

from tools import catalog
from tools.disc import wrap

APP_NAME = "SheepWeb"
VOLUME_LABEL = "SheepWeb"
EXPECTED_CREATOR = b"ShWb"
EXPECTED_TYPE = b"APPL"
EXPECTED_SIZE_BYTES = 16 * 1024 * 1024

MACBINARY_HEADER_LEN = 128
MIN_VOLUME_BYTES = 4 * 1024 * 1024
MAX_HFS_VOLUME_BYTES = 2 * 1024 * 1024 * 1024
SECTOR_ALIGN = 2048
MAX_HFS_ALLOC_BLOCKS = 65535


@dataclass(frozen=True)
class MacBinaryFile:
    name: str
    ftype: bytes
    fcreator: bytes
    flags_hi: int
    flags_lo: int
    data_fork: bytes
    rsrc_fork: bytes
    header: bytes


@dataclass(frozen=True)
class ResourceEntry:
    res_type: bytes
    res_id: int
    attrs: int
    name: bytes | None
    data: bytes


def _pad128(length: int) -> int:
    return (length + 127) & ~127


def compute_hfs_volume_size(data_fork_len: int, rsrc_fork_len: int) -> int:
    """Compute a conservative sector-aligned classic HFS volume size."""
    if data_fork_len < 0 or rsrc_fork_len < 0:
        raise ValueError("Fork lengths must be non-negative")
    content = data_fork_len + rsrc_fork_len
    base_overhead = 2 * 1024 * 1024
    raw = content + base_overhead + (content // 50)
    est_unit = max(512, ((raw // MAX_HFS_ALLOC_BLOCKS) + 511) & ~511)
    raw += 4 * est_unit
    aligned = max(MIN_VOLUME_BYTES, ((raw + SECTOR_ALIGN - 1) // SECTOR_ALIGN) * SECTOR_ALIGN)
    if aligned > MAX_HFS_VOLUME_BYTES:
        raise ValueError(
            f"Computed classic HFS volume size {aligned} exceeds 2 GiB limit ({MAX_HFS_VOLUME_BYTES})"
        )
    return aligned


def parse_macbinary(blob: bytes, *, strict_length: bool = True) -> MacBinaryFile:
    """Parse and validate a MacBinary II file including CRC-16/XMODEM and fork bounds."""
    if len(blob) < MACBINARY_HEADER_LEN:
        raise ValueError(f"MacBinary truncated: {len(blob)} < {MACBINARY_HEADER_LEN}")
    hdr = blob[:MACBINARY_HEADER_LEN]
    if hdr[0] != 0 or hdr[74] != 0:
        raise ValueError("MacBinary reserved header byte nonzero")
    sec_len = struct.unpack_from(">H", hdr, 120)[0]
    if sec_len != 0:
        raise ValueError(f"MacBinary secondary header unsupported: {sec_len}")
    name_len = hdr[1]
    if not (1 <= name_len <= 63):
        raise ValueError(f"MacBinary invalid filename length: {name_len}")
    expected_crc = binascii.crc_hqx(hdr[:124], 0)
    actual_crc = struct.unpack_from(">H", hdr, 124)[0]
    if actual_crc != expected_crc:
        raise ValueError(
            f"MacBinary CRC-16 mismatch: expected 0x{expected_crc:04x}, got 0x{actual_crc:04x}"
        )
    data_len, rsrc_len = struct.unpack_from(">II", hdr, 83)
    if data_len > 0x7FFFFFFF or rsrc_len > 0x7FFFFFFF:
        raise ValueError("MacBinary fork length exceeds signed 32-bit limit")
    data_padded = _pad128(data_len)
    rsrc_padded = _pad128(rsrc_len)
    rsrc_off = MACBINARY_HEADER_LEN + data_padded
    total_min = rsrc_off + rsrc_len
    total_padded = rsrc_off + rsrc_padded
    if len(blob) < total_min:
        raise ValueError(
            f"MacBinary truncated forks: have {len(blob)} bytes, need at least {total_min}"
        )
    if strict_length and len(blob) != total_padded:
        raise ValueError(
            f"MacBinary length mismatch: have {len(blob)} bytes, expected {total_padded}"
        )
    name = hdr[2 : 2 + name_len].decode("mac_roman")
    if ":" in name:
        raise ValueError(f"MacBinary filename contains colon: {name!r}")
    return MacBinaryFile(
        name=name,
        ftype=bytes(hdr[65:69]),
        fcreator=bytes(hdr[69:73]),
        flags_hi=hdr[73],
        flags_lo=hdr[101],
        data_fork=bytes(blob[MACBINARY_HEADER_LEN : MACBINARY_HEADER_LEN + data_len]),
        rsrc_fork=bytes(blob[rsrc_off : rsrc_off + rsrc_len]),
        header=bytes(hdr),
    )


def parse_resource_fork(fork: bytes) -> tuple[int, list[ResourceEntry]]:
    """Parse a classic Mac Resource Manager fork into (map_attrs, entries)."""
    if len(fork) < 16:
        raise ValueError(f"Resource fork truncated: {len(fork)} < 16")
    data_off, map_off, data_len, map_len = struct.unpack_from(">IIII", fork, 0)
    data_end = data_off + data_len
    map_end = map_off + map_len
    if data_off < 16 or data_end > len(fork):
        raise ValueError("Resource data region out of bounds")
    if map_off < 16 or map_len < 30 or map_end > len(fork):
        raise ValueError("Resource map region out of bounds")
    if not (data_end <= map_off or map_end <= data_off):
        raise ValueError("Resource data and map regions overlap")

    rmap = fork[map_off:map_end]
    map_attrs = struct.unpack_from(">H", rmap, 22)[0]
    type_list_off = struct.unpack_from(">H", rmap, 24)[0]
    name_list_off = struct.unpack_from(">H", rmap, 26)[0]
    if type_list_off < 28 or type_list_off + 2 > map_len:
        raise ValueError("Resource type list offset out of bounds")
    if name_list_off < type_list_off or name_list_off > map_len:
        raise ValueError("Resource name list offset out of bounds")

    raw_type_count = struct.unpack_from(">h", rmap, type_list_off)[0]
    type_count = raw_type_count + 1
    if type_count < 0:
        raise ValueError(f"Invalid resource type count: {type_count}")
    type_table_end = type_list_off + 2 + type_count * 8
    if type_table_end > map_len:
        raise ValueError("Resource type list truncated")

    seen: set[tuple[bytes, int]] = set()
    entries: list[ResourceEntry] = []

    for i in range(type_count):
        pos = type_list_off + 2 + i * 8
        res_type = bytes(rmap[pos : pos + 4])
        count_minus_1, ref_off = struct.unpack_from(">HH", rmap, pos + 4)
        res_count = count_minus_1 + 1
        ref_start = type_list_off + ref_off
        ref_end = ref_start + res_count * 12
        if ref_start < type_table_end or ref_end > name_list_off:
            raise ValueError(f"Resource reference list out of bounds for {res_type!r}")

        for j in range(res_count):
            rpos = ref_start + j * 12
            res_id, name_off, attr_and_off, _handle = struct.unpack_from(">hhII", rmap, rpos)
            attrs = (attr_and_off >> 24) & 0xFF
            rel_data_off = attr_and_off & 0x00FFFFFF
            key = (res_type, res_id)
            if key in seen:
                raise ValueError(f"Duplicate resource ({res_type!r}, {res_id})")
            seen.add(key)

            name: bytes | None = None
            if name_off != -1:
                if name_off < 0:
                    raise ValueError(f"Negative resource name offset for {key!r}")
                npos = name_list_off + name_off
                if npos >= map_len:
                    raise ValueError(f"Resource name offset out of bounds for {key!r}")
                nlen = rmap[npos]
                if npos + 1 + nlen > map_len:
                    raise ValueError(f"Resource name truncated for {key!r}")
                name = bytes(rmap[npos + 1 : npos + 1 + nlen])

            abs_data_off = data_off + rel_data_off
            if abs_data_off + 4 > data_end:
                raise ValueError(f"Resource data header out of bounds for {key!r}")
            rlen = struct.unpack_from(">I", fork, abs_data_off)[0]
            if abs_data_off + 4 + rlen > data_end:
                raise ValueError(f"Resource data truncated for {key!r}")
            rdata = bytes(fork[abs_data_off + 4 : abs_data_off + 4 + rlen])
            entries.append(
                ResourceEntry(
                    res_type=res_type,
                    res_id=res_id,
                    attrs=attrs,
                    name=name,
                    data=rdata,
                )
            )

    return map_attrs, entries


def get_resource(
    entries: list[ResourceEntry], res_type: bytes, res_id: int
) -> ResourceEntry | None:
    """Return the exact matching (res_type, res_id) entry or None."""
    for entry in entries:
        if entry.res_type == res_type and entry.res_id == res_id:
            return entry
    return None


def verify_sheepweb_macbinary(bin_bytes: bytes) -> dict:
    """Validate SheepWeb MacBinary II metadata, SIZE (-1), BNDL, FREF, and 'open'."""
    mb = parse_macbinary(bin_bytes, strict_length=False)
    if mb.ftype != EXPECTED_TYPE or mb.fcreator != EXPECTED_CREATOR:
        raise ValueError(
            f"Expected {EXPECTED_TYPE!r}/{EXPECTED_CREATOR!r}, got {mb.ftype!r}/{mb.fcreator!r}"
        )
    if mb.data_fork[:12] != b"Joy!peffpwpc":
        raise ValueError(f"Expected PPC PEF data fork, got {mb.data_fork[:12]!r}")

    _, entries = parse_resource_fork(mb.rsrc_fork)

    size_res = get_resource(entries, b"SIZE", -1)
    if size_res is None or len(size_res.data) < 10:
        raise ValueError("Missing or truncated SIZE (-1) resource")
    pref, minimum = struct.unpack_from(">II", size_res.data, 2)
    if pref != EXPECTED_SIZE_BYTES or minimum != EXPECTED_SIZE_BYTES:
        raise ValueError(
            f"Unexpected SIZE (-1): preferred={pref}, min={minimum} (expected {EXPECTED_SIZE_BYTES})"
        )

    bndl = get_resource(entries, b"BNDL", 128)
    if bndl is None or len(bndl.data) < 8:
        raise ValueError("Missing BNDL (128)")
    owner, ver, num_types_m1 = struct.unpack_from(">4sHH", bndl.data, 0)
    if owner != EXPECTED_CREATOR:
        raise ValueError(f"BNDL owner mismatch: {owner!r}")
    if ver != 0 or num_types_m1 != 1:
        raise ValueError(f"Unexpected BNDL header: ver={ver}, num_types_m1={num_types_m1}")

    open_res = get_resource(entries, b"open", 128)
    if open_res is None or len(open_res.data) < 8:
        raise ValueError("Missing 'open' (128)")
    open_owner, reserved, count = struct.unpack_from(">4sHH", open_res.data, 0)
    if open_owner != EXPECTED_CREATOR or reserved != 0 or count != 3:
        raise ValueError(f"Unexpected 'open' (128) header: {open_owner!r} {reserved} {count}")
    types = [open_res.data[8 + 4 * i : 12 + 4 * i] for i in range(count)]
    if types != [b"HTML", b"TEXT", b"****"]:
        raise ValueError(f"Unexpected 'open' (128) types: {types!r}")

    expected_frefs = [
        (128, b"APPL"),
        (129, b"HTML"),
        (130, b"TEXT"),
        (131, b"****"),
    ]
    for res_id, ftype in expected_frefs:
        fref = get_resource(entries, b"FREF", res_id)
        if fref is None or len(fref.data) < 7 or fref.data[:4] != ftype:
            raise ValueError(f"Missing or invalid FREF ({res_id}) for {ftype!r}")

    for icon_type in (b"ICN#", b"icl8", b"ics#", b"ics8"):
        if get_resource(entries, icon_type, 128) is None:
            raise ValueError(f"Missing icon resource {icon_type!r} (128)")

    return {
        "data_fork_len": len(mb.data_fork),
        "rsrc_fork_len": len(mb.rsrc_fork),
        "data_sha256": hashlib.sha256(mb.data_fork).hexdigest(),
        "rsrc_sha256": hashlib.sha256(mb.rsrc_fork).hexdigest(),
        "size_bytes": pref,
        "resource_count": len(entries),
    }


def build_sheepweb_disc(bin_path: Path, out_dsk: Path) -> dict:
    bin_bytes = bin_path.read_bytes()
    info = verify_sheepweb_macbinary(bin_bytes)
    vol_bytes = compute_hfs_volume_size(info["data_fork_len"], info["rsrc_fork_len"])

    out_dsk.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=out_dsk.parent) as work:
        env = dict(os.environ, HOME=work)
        raw_dsk = Path(work) / "volume.dsk"
        with raw_dsk.open("xb") as f:
            f.truncate(vol_bytes)

        subprocess.run(
            ["hformat", "-l", VOLUME_LABEL, str(raw_dsk)],
            env=env,
            check=True,
            stdout=subprocess.DEVNULL,
        )
        try:
            app_copy = Path(work) / f"{APP_NAME}.bin"
            app_copy.write_bytes(bin_bytes)
            subprocess.run(
                ["hcopy", "-m", str(app_copy), f":{APP_NAME}"],
                env=env,
                check=True,
                stdout=subprocess.DEVNULL,
            )
        finally:
            umount = subprocess.run(
                ["humount"],
                env=env,
                check=False,
                stdout=subprocess.DEVNULL,
                stderr=subprocess.PIPE,
            )
            if umount.returncode != 0:
                print(
                    f"warning: humount exited {umount.returncode}: "
                    f"{umount.stderr.decode('utf-8', errors='replace').strip()}",
                    file=sys.stderr,
                )

        raw_vol = raw_dsk.read_bytes()
        wrapped = wrap(raw_vol, VOLUME_LABEL)
        files = catalog.inventory(wrapped[64 * 512 :])
        if set(files) != {APP_NAME}:
            raise ValueError(f"Unexpected HFS inventory: {sorted(files)}")

        tmp_out = Path(work) / out_dsk.name
        tmp_out.write_bytes(wrapped)
        tmp_out.replace(out_dsk)

    return {
        **info,
        "dsk_path": str(out_dsk),
        "dsk_bytes": len(wrapped),
        "dsk_sha256": hashlib.sha256(wrapped).hexdigest(),
        "volume_bytes": vol_bytes,
    }


def main() -> int:
    parser = argparse.ArgumentParser(description="Build wrapped HFS disc for SheepWeb")
    parser.add_argument(
        "--input",
        type=Path,
        default=ROOT / "build/webview/sheepweb/SheepWeb.bin",
        help="Path to Retro68 SheepWeb.bin",
    )
    parser.add_argument(
        "--output",
        type=Path,
        default=ROOT / "out/webview/SheepWeb.dsk",
        help="Output wrapped HFS .dsk path",
    )
    args = parser.parse_args()
    result = build_sheepweb_disc(args.input, args.output)
    print(
        f"OK {result['dsk_path']} ({result['dsk_bytes']} bytes, "
        f"sha256={result['dsk_sha256']}, "
        f"data={result['data_fork_len']}, rsrc={result['rsrc_fork_len']}, "
        f"resources={result['resource_count']})"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
