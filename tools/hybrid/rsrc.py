"""Classic Mac Resource Manager fork and MacBinary II codecs with strict bounds checks."""
from __future__ import annotations

import binascii
from dataclasses import dataclass
import struct


MACBINARY_HEADER_LEN = 128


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
    if strict_length and len(blob) < total_padded:
        raise ValueError(
            f"MacBinary truncated fork padding: have {len(blob)} bytes, need {total_padded}"
        )
    if strict_length and len(blob) != total_padded:
        raise ValueError(
            f"MacBinary trailing bytes: have {len(blob)} bytes, expected {total_padded}"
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


def build_macbinary(
    template_header: bytes | None,
    *,
    name: str | None = None,
    ftype: bytes | None = None,
    fcreator: bytes | None = None,
    flags_hi: int | None = None,
    flags_lo: int | None = None,
    data_fork: bytes,
    rsrc_fork: bytes,
) -> bytes:
    """Build a MacBinary II file with valid 128-byte header, padding, and CRC-16/XMODEM."""
    if template_header is None:
        hdr = bytearray(MACBINARY_HEADER_LEN)
        hdr[122] = 129
        hdr[123] = 129
    else:
        if len(template_header) != MACBINARY_HEADER_LEN:
            raise ValueError("MacBinary template header must be 128 bytes")
        hdr = bytearray(template_header)

    if name is not None:
        encoded = name.encode("mac_roman")
        if not (1 <= len(encoded) <= 63) or b":" in encoded:
            raise ValueError(f"Invalid MacBinary name: {name!r}")
        hdr[1] = len(encoded)
        hdr[2:65] = encoded.ljust(63, b"\x00")
    if ftype is not None:
        if len(ftype) != 4:
            raise ValueError("File type must be 4 bytes")
        hdr[65:69] = ftype
    if fcreator is not None:
        if len(fcreator) != 4:
            raise ValueError("File creator must be 4 bytes")
        hdr[69:73] = fcreator
    if flags_hi is not None:
        hdr[73] = flags_hi & 0xFF
    if flags_lo is not None:
        hdr[101] = flags_lo & 0xFF

    hdr[0] = 0
    hdr[74] = 0
    struct.pack_into(">II", hdr, 83, len(data_fork), len(rsrc_fork))
    struct.pack_into(">H", hdr, 120, 0)
    hdr[122] = 129
    hdr[123] = 129
    crc = binascii.crc_hqx(hdr[:124], 0)
    struct.pack_into(">H", hdr, 124, crc)
    hdr[126:128] = b"\x00\x00"

    data_pad = b"\x00" * (_pad128(len(data_fork)) - len(data_fork))
    rsrc_pad = b"\x00" * (_pad128(len(rsrc_fork)) - len(rsrc_fork))
    return bytes(hdr) + data_fork + data_pad + rsrc_fork + rsrc_pad


def parse_resource_fork(fork: bytes) -> tuple[int, list[ResourceEntry]]:
    """Parse a classic Mac Resource Manager fork into (map_attrs, entries).

    Preserves exact (type, id) identity across types sharing an ID and rejects
    truncation, overlapping regions, out-of-bounds offsets, and duplicate (type, id) pairs.
    """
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
    if name_list_off < 28 or name_list_off > map_len:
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


def build_resource_fork(entries: list[ResourceEntry], map_attrs: int = 0) -> bytes:
    """Serialize ResourceEntry items into a canonical classic Mac Resource Manager fork."""
    by_type: dict[bytes, list[ResourceEntry]] = {}
    seen: set[tuple[bytes, int]] = set()
    for entry in entries:
        if len(entry.res_type) != 4:
            raise ValueError(f"Resource type must be 4 bytes: {entry.res_type!r}")
        if not (-32768 <= entry.res_id <= 32767):
            raise ValueError(f"Resource ID out of signed 16-bit range: {entry.res_id}")
        key = (entry.res_type, entry.res_id)
        if key in seen:
            raise ValueError(f"Duplicate resource ({entry.res_type!r}, {entry.res_id})")
        seen.add(key)
        if entry.name is not None and len(entry.name) > 255:
            raise ValueError(f"Resource name exceeds 255 bytes for {key!r}")
        by_type.setdefault(entry.res_type, []).append(entry)

    data_buf = bytearray()
    ref_offsets: dict[tuple[bytes, int], int] = {}
    for res_type, items in by_type.items():
        for entry in items:
            if len(data_buf) > 0x00FFFFFF:
                raise ValueError("Resource data fork exceeds 24-bit offset limit")
            ref_offsets[(res_type, entry.res_id)] = len(data_buf)
            data_buf += struct.pack(">I", len(entry.data))
            data_buf += entry.data

    data_off = 256
    data_len = len(data_buf)

    type_count = len(by_type)
    type_list = bytearray(struct.pack(">h", type_count - 1))
    ref_lists = bytearray()
    name_list = bytearray()

    type_table_len = 2 + type_count * 8
    for res_type, items in by_type.items():
        ref_off = type_table_len + len(ref_lists)
        if ref_off > 0xFFFF:
            raise ValueError("Resource reference list offset exceeds 16-bit limit")
        type_list += struct.pack(">4sHH", res_type, len(items) - 1, ref_off)
        for entry in items:
            if entry.name is None:
                name_off = -1
            else:
                if len(name_list) > 0x7FFF:
                    raise ValueError("Resource name list offset exceeds signed 16-bit limit")
                name_off = len(name_list)
                name_list.append(len(entry.name))
                name_list += entry.name
            rel_off = ref_offsets[(res_type, entry.res_id)]
            attr_and_off = ((entry.attrs & 0xFF) << 24) | (rel_off & 0x00FFFFFF)
            ref_lists += struct.pack(">hhII", entry.res_id, name_off, attr_and_off, 0)

    type_list_off = 28
    name_list_off = type_list_off + len(type_list) + len(ref_lists)
    if name_list_off > 0xFFFF:
        raise ValueError("Resource name list offset exceeds 16-bit limit")

    map_header = bytearray(28)
    struct.pack_into(">HHH", map_header, 22, map_attrs & 0xFFFF, type_list_off, name_list_off)
    map_buf = bytes(map_header) + bytes(type_list) + bytes(ref_lists) + bytes(name_list)

    map_off = data_off + data_len
    map_len = len(map_buf)
    header = bytearray(data_off)
    struct.pack_into(">IIII", header, 0, data_off, map_off, data_len, map_len)
    return bytes(header) + bytes(data_buf) + map_buf


def get_resource(
    entries: list[ResourceEntry], res_type: bytes, res_id: int
) -> ResourceEntry | None:
    """Return the exact matching (res_type, res_id) entry or None."""
    for entry in entries:
        if entry.res_type == res_type and entry.res_id == res_id:
            return entry
    return None


def set_resource(
    entries: list[ResourceEntry],
    res_type: bytes,
    res_id: int,
    data: bytes,
    *,
    attrs: int = 0,
    name: bytes | None = None,
) -> list[ResourceEntry]:
    """Return a new entry list with (res_type, res_id) replaced or appended."""
    updated = ResourceEntry(res_type=res_type, res_id=res_id, attrs=attrs, name=name, data=data)
    out: list[ResourceEntry] = []
    replaced = False
    for entry in entries:
        if entry.res_type == res_type and entry.res_id == res_id:
            out.append(updated)
            replaced = True
        else:
            out.append(entry)
    if not replaced:
        out.append(updated)
    return out
