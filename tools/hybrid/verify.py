"""Strict verifier for packaged Hybrid 1.0 applications (.bin MacBinary II or wrapped HFS .dsk)."""
from __future__ import annotations

import argparse
import hashlib
import json
from pathlib import Path
import struct
import sys

if __package__ in (None, ""):
    sys.path.insert(0, str(Path(__file__).resolve().parents[2]))

from tools import catalog
from tools.hybrid import (
    CFRG_RES_ID,
    CFRG_RES_TYPE,
    FEAT_STREAMS,
    FEAT_SURFACE,
    FEAT_V11_KNOWN_MASK,
    FEAT_VIEWPORT_TILES,
    FORMAT_MAJOR,
    MANIFEST_RES_ID,
    MANIFEST_RES_TYPE,
    MODULE_ABI_V11_VERSION,
    MODULE_ABI_VERSION,
)
from tools.hybrid.cfrg import verify_cfrg
from tools.hybrid.manifest import (
    canonical_package_digest_bytes,
    decode_manifest,
    wasm_payload_length,
)
from tools.hybrid.rsrc import get_resource, parse_macbinary, parse_resource_fork
from tools.hybrid.sign import parse_shsg_v1, verify_shsg_v1_signature


PEF_HEADER_MAGIC = b"Joy!peffpwpc"

CORE_WASM_EXPORTS = frozenset({
    "memory",
    "sh_abi_version",
    "sh_alloc",
    "sh_free",
    "sh_dispatch",
    "sh_close",
})
EXPECTED_EXPORT_COUNTS = {0: 6, 1: 7, 2: 8, 3: 9, 4: 7, 5: 8, 6: 9, 7: 10}
EXPECTED_ABI_VERSIONS = frozenset({MODULE_ABI_VERSION, MODULE_ABI_V11_VERSION})

# Benign LLVM/lld wasm32 linker exports permitted alongside the exact contract set.
BENIGN_LINKER_EXPORTS: dict[str, int] = {
    "__data_end": 0x03,                # global
    "__heap_base": 0x03,               # global
    "__indirect_function_table": 0x01, # table
}

_WASM_I32 = 0x7F
EXPECTED_EXPORT_SIGNATURES: dict[str, tuple[tuple[int, ...], tuple[int, ...]]] = {
    "sh_abi_version": ((), (_WASM_I32,)),
    "sh_alloc": ((_WASM_I32,), (_WASM_I32,)),
    "sh_free": ((_WASM_I32, _WASM_I32), ()),
    "sh_dispatch": ((_WASM_I32,) * 6, (_WASM_I32,)),
    "sh_close": ((_WASM_I32,), (_WASM_I32,)),
    "sh_render_tile": ((_WASM_I32,) * 7, (_WASM_I32,)),
    "sh_stream_commit": ((_WASM_I32,) * 8, (_WASM_I32,)),
    "sh_stream_export": ((_WASM_I32,) * 5, (_WASM_I32,)),
    "sh_render_surface": ((_WASM_I32,) * 6, (_WASM_I32,)),
}


def expected_wasm_exports(optional_features: int, *, required_features: int = 0) -> frozenset[str]:
    """Return the exact required export set for a Hybrid 1.0/1.1 feature mask."""
    if required_features & ~FEAT_V11_KNOWN_MASK:
        raise ValueError(f"Unknown required_features bits: 0x{required_features:04x}")
    if optional_features & ~FEAT_V11_KNOWN_MASK:
        raise ValueError(f"Unknown optional_features bits: 0x{optional_features:04x}")
    features = optional_features | required_features
    names = set(CORE_WASM_EXPORTS)
    if features & FEAT_VIEWPORT_TILES:
        names.add("sh_render_tile")
    if features & FEAT_STREAMS:
        names.add("sh_stream_commit")
        names.add("sh_stream_export")
    if features & FEAT_SURFACE:
        names.add("sh_render_surface")
    return frozenset(names)


def _read_uleb128(data: bytes, pos: int, end: int) -> tuple[int, int]:
    val = 0
    shift = 0
    while True:
        if pos >= end:
            raise ValueError("Truncated ULEB128 in Wasm module")
        b = data[pos]
        pos += 1
        val |= (b & 0x7F) << shift
        if (b & 0x80) == 0:
            return val, pos
        shift += 7
        if shift > 35:
            raise ValueError("ULEB128 overflow in Wasm module")


def _read_sleb128_i32(data: bytes, pos: int, end: int) -> tuple[int, int]:
    val = 0
    shift = 0
    while True:
        if pos >= end:
            raise ValueError("Truncated SLEB128 in Wasm module")
        b = data[pos]
        pos += 1
        val |= (b & 0x7F) << shift
        shift += 7
        if (b & 0x80) == 0:
            if shift < 32 and (b & 0x40):
                val |= -(1 << shift)
            return val & 0xFFFFFFFF, pos
        if shift >= 35:
            raise ValueError("SLEB128 overflow in Wasm module")


def read_wasm_max_pages(wasm_bytes: bytes) -> int | None:
    """Return declared max_pages from a Wasm module's memory section, or None if absent."""
    if len(wasm_bytes) < 8 or wasm_bytes[:8] != b"\x00asm\x01\x00\x00\x00":
        raise ValueError("Invalid Wasm magic or version")
    pos = 8
    end = len(wasm_bytes)
    max_pages_seen: int | None = None
    while pos < end:
        sec_id = wasm_bytes[pos]
        pos += 1
        sec_len, pos = _read_uleb128(wasm_bytes, pos, end)
        sec_end = pos + sec_len
        if sec_end > end:
            raise ValueError("Truncated Wasm section")
        if sec_id == 5:
            count, p = _read_uleb128(wasm_bytes, pos, sec_end)
            for _ in range(count):
                if p >= sec_end:
                    raise ValueError("Truncated Wasm memory section")
                flags = wasm_bytes[p]
                p += 1
                min_pages, p = _read_uleb128(wasm_bytes, p, sec_end)
                if (flags & 0x01) == 0:
                    raise ValueError("Wasm memory must declare explicit max_pages")
                max_pages, p = _read_uleb128(wasm_bytes, p, sec_end)
                if max_pages == 0 or max_pages < min_pages:
                    raise ValueError(f"Invalid Wasm memory bounds: min={min_pages} max={max_pages}")
                if max_pages_seen is None or max_pages > max_pages_seen:
                    max_pages_seen = max_pages
            if p != sec_end:
                raise ValueError("Trailing bytes in Wasm memory section")
        pos = sec_end
    return max_pages_seen


def validate_wasm_exports_for_features(
    wasm_bytes: bytes,
    optional_features: int,
    *,
    required_features: int = 0,
    check_abi_version: bool = False,
) -> list[str]:
    """Validate structural invariants, exact export set, signatures, and benign linker exports."""
    features = optional_features | required_features
    want = expected_wasm_exports(optional_features, required_features=required_features)
    if len(wasm_bytes) < 8 or wasm_bytes[:8] != b"\x00asm\x01\x00\x00\x00":
        raise ValueError("Invalid Wasm magic or version")
    pos = 8
    end = len(wasm_bytes)
    has_bounded_mem = False
    seen_type_section = False
    seen_import_section = False
    seen_func_section = False
    seen_mem_section = False
    seen_export_section = False
    seen_code_section = False
    mem_count = 0
    types: list[tuple[tuple[int, ...], tuple[int, ...]]] = []
    func_types: list[int] = []
    exports: dict[str, tuple[int, int]] = {}
    code_bodies: list[bytes] = []
    while pos < end:
        sec_id = wasm_bytes[pos]
        pos += 1
        sec_len, pos = _read_uleb128(wasm_bytes, pos, end)
        sec_end = pos + sec_len
        if sec_end > end:
            raise ValueError("Truncated Wasm section")
        if sec_id == 1:
            if seen_type_section:
                raise ValueError("Duplicate Wasm type section")
            seen_type_section = True
            count, p = _read_uleb128(wasm_bytes, pos, sec_end)
            for _ in range(count):
                if p >= sec_end or wasm_bytes[p] != 0x60:
                    raise ValueError("Invalid Wasm functype tag")
                p += 1
                nparams, p = _read_uleb128(wasm_bytes, p, sec_end)
                if p + nparams > sec_end:
                    raise ValueError("Truncated Wasm functype params")
                params = tuple(wasm_bytes[p : p + nparams])
                p += nparams
                nresults, p = _read_uleb128(wasm_bytes, p, sec_end)
                if p + nresults > sec_end:
                    raise ValueError("Truncated Wasm functype results")
                results = tuple(wasm_bytes[p : p + nresults])
                p += nresults
                types.append((params, results))
            if p != sec_end:
                raise ValueError("Trailing bytes in Wasm type section")
        elif sec_id == 2:
            if seen_import_section:
                raise ValueError("Duplicate Wasm import section")
            seen_import_section = True
            count, p = _read_uleb128(wasm_bytes, pos, sec_end)
            if count != 0:
                raise ValueError(f"Wasm module must have zero imports, found {count}")
            if p != sec_end:
                raise ValueError("Trailing bytes in Wasm import section")
        elif sec_id == 3:
            if seen_func_section:
                raise ValueError("Duplicate Wasm function section")
            seen_func_section = True
            count, p = _read_uleb128(wasm_bytes, pos, sec_end)
            for _ in range(count):
                tidx, p = _read_uleb128(wasm_bytes, p, sec_end)
                func_types.append(tidx)
            if p != sec_end:
                raise ValueError("Trailing bytes in Wasm function section")
        elif sec_id == 5:
            if seen_mem_section:
                raise ValueError("Duplicate Wasm memory section")
            seen_mem_section = True
            count, p = _read_uleb128(wasm_bytes, pos, sec_end)
            if count > 1:
                raise ValueError(f"Wasm module must declare at most 1 memory, found {count}")
            mem_count = count
            for _ in range(count):
                if p >= sec_end:
                    raise ValueError("Truncated Wasm memory section")
                flags = wasm_bytes[p]
                p += 1
                if flags & ~0x01:
                    raise ValueError(f"Unsupported Wasm memory flags: 0x{flags:02x}")
                min_pages, p = _read_uleb128(wasm_bytes, p, sec_end)
                if (flags & 0x01) == 0:
                    raise ValueError("Wasm memory must declare explicit max_pages")
                max_pages, p = _read_uleb128(wasm_bytes, p, sec_end)
                if max_pages == 0 or max_pages < min_pages or max_pages > 65536:
                    raise ValueError(f"Invalid Wasm memory bounds: min={min_pages} max={max_pages}")
                has_bounded_mem = True
            if p != sec_end:
                raise ValueError("Trailing bytes in Wasm memory section")
        elif sec_id == 7:
            if seen_export_section:
                raise ValueError("Duplicate Wasm export section")
            seen_export_section = True
            count, p = _read_uleb128(wasm_bytes, pos, sec_end)
            for _ in range(count):
                nlen, p = _read_uleb128(wasm_bytes, p, sec_end)
                if p + nlen + 1 > sec_end:
                    raise ValueError("Truncated Wasm export entry")
                ename = wasm_bytes[p : p + nlen].decode("utf-8")
                p += nlen
                ekind = wasm_bytes[p]
                p += 1
                eidx, p = _read_uleb128(wasm_bytes, p, sec_end)
                if ename in exports:
                    raise ValueError(f"Duplicate Wasm export: {ename!r}")
                exports[ename] = (ekind, eidx)
            if p != sec_end:
                raise ValueError("Trailing bytes in Wasm export section")
        elif sec_id == 8:
            raise ValueError("Wasm start section is forbidden")
        elif sec_id == 10:
            if seen_code_section:
                raise ValueError("Duplicate Wasm code section")
            seen_code_section = True
            count, p = _read_uleb128(wasm_bytes, pos, sec_end)
            for _ in range(count):
                blen, p = _read_uleb128(wasm_bytes, p, sec_end)
                if p + blen > sec_end:
                    raise ValueError("Truncated Wasm code body")
                code_bodies.append(wasm_bytes[p : p + blen])
                p += blen
            if p != sec_end:
                raise ValueError("Trailing bytes in Wasm code section")
        pos = sec_end

    mem_exp = exports.get("memory")
    if not has_bounded_mem or mem_exp is None or mem_exp[0] != 0x02 or mem_exp[1] >= mem_count:
        raise ValueError("Wasm module missing bounded exported 'memory'")

    contract_exports: dict[str, tuple[int, int]] = {}
    for ename, (ekind, eidx) in exports.items():
        if ename in BENIGN_LINKER_EXPORTS:
            want_kind = BENIGN_LINKER_EXPORTS[ename]
            if ekind != want_kind:
                raise ValueError(
                    f"Benign linker export {ename!r} kind mismatch: "
                    f"expected 0x{want_kind:02x}, got 0x{ekind:02x}"
                )
            continue
        contract_exports[ename] = (ekind, eidx)

    got = frozenset(contract_exports.keys())
    if got != want:
        raise ValueError(
            f"Wasm export mismatch for features=0x{features:04x}: "
            f"expected {sorted(want)} ({EXPECTED_EXPORT_COUNTS[features]}), "
            f"got {sorted(got)} ({len(got)})"
        )
    for ename, (ekind, eidx) in contract_exports.items():
        if ename == "memory":
            continue
        if ekind != 0x00:
            raise ValueError(f"Export {ename!r} must be a function (kind 0x00), got 0x{ekind:02x}")
        if eidx >= len(func_types):
            raise ValueError(f"Export {ename!r} function index {eidx} out of bounds")
        tidx = func_types[eidx]
        if tidx >= len(types):
            raise ValueError(f"Export {ename!r} type index {tidx} out of bounds")
        got_sig = types[tidx]
        want_sig = EXPECTED_EXPORT_SIGNATURES[ename]
        if got_sig != want_sig:
            raise ValueError(
                f"Export {ename!r} signature mismatch: expected {want_sig}, got {got_sig}"
            )
    if len(code_bodies) != len(func_types):
        raise ValueError(
            f"Wasm code section count mismatch: {len(code_bodies)} bodies for {len(func_types)} functions"
        )
    if check_abi_version:
        abi_idx = contract_exports["sh_abi_version"][1]
        if abi_idx >= len(code_bodies):
            raise ValueError(f"sh_abi_version code index {abi_idx} out of bounds")
        body = code_bodies[abi_idx]
        if len(body) < 4 or body[0] != 0x00 or body[1] != 0x41 or body[-1] != 0x0B:
            raise ValueError("sh_abi_version() body must be canonical i32.const")
        abi_val, end_pos = _read_sleb128_i32(body, 2, len(body) - 1)
        if end_pos != len(body) - 1:
            raise ValueError("sh_abi_version() body must be canonical i32.const")
        if abi_val not in EXPECTED_ABI_VERSIONS:
            raise ValueError(
                f"Unsupported sh_abi_version() return value: 0x{abi_val:08x}"
            )
    return sorted(got)


def verify_forks(
    data_fork: bytes,
    rsrc_fork: bytes,
    *,
    ftype: bytes = b"APPL",
    extract_payload: bool = False,
    expected_major: int = FORMAT_MAJOR,
    expected_minor: int | None = None,
    require_signed: bool = False,
) -> dict:
    """Verify hybrid package invariants (including optional SHSG v1 signature) on raw forks."""
    if ftype != b"APPL":
        raise ValueError(f"Expected APPL file type, got {ftype!r}")
    if not data_fork.startswith(PEF_HEADER_MAGIC):
        raise ValueError("Data fork does not start with PowerPC PEF header")

    _, entries = parse_resource_fork(rsrc_fork)
    manifest_entry = get_resource(entries, MANIFEST_RES_TYPE, MANIFEST_RES_ID)
    if manifest_entry is None:
        raise ValueError("Missing 'ShHM' resource ID 128")
    manifest = decode_manifest(
        manifest_entry.data, expected_major=expected_major, expected_minor=expected_minor
    )

    cfrg_entry = get_resource(entries, CFRG_RES_TYPE, CFRG_RES_ID)
    if cfrg_entry is None:
        raise ValueError("Missing 'cfrg' resource ID 0")
    verify_cfrg(cfrg_entry.data, manifest.pef_length)

    expected_data_len = manifest.payload_offset + manifest.payload_length
    if len(data_fork) != expected_data_len:
        raise ValueError(
            f"Data fork length mismatch: got {len(data_fork)}, expected {expected_data_len}"
        )
    pad = data_fork[manifest.pef_length : manifest.payload_offset]
    if any(b != 0 for b in pad):
        raise ValueError("Non-zero padding byte between PEF and trailing payload")

    wasm_len = wasm_payload_length(manifest)
    pef = data_fork[: manifest.pef_length]
    wasm_payload = data_fork[manifest.payload_offset : manifest.payload_offset + wasm_len]
    pef_sha = hashlib.sha256(pef).digest()
    payload_sha = hashlib.sha256(wasm_payload).digest()
    if pef_sha != manifest.pef_sha256:
        raise ValueError(
            f"PEF SHA-256 mismatch: expected {manifest.pef_sha256.hex()}, got {pef_sha.hex()}"
        )
    if payload_sha != manifest.payload_sha256:
        raise ValueError(
            f"Payload SHA-256 mismatch: expected {manifest.payload_sha256.hex()}, got {payload_sha.hex()}"
        )

    canonical_digest_32 = canonical_package_digest_bytes(
        manifest_entry.data, expected_major=expected_major, expected_minor=expected_minor
    )

    sig_info: dict | None = None
    if manifest.sig_length > 0:
        shsg_block = data_fork[manifest.sig_offset : manifest.sig_offset + manifest.sig_length]
        sig = parse_shsg_v1(shsg_block)
        if not verify_shsg_v1_signature(sig, canonical_digest_32):
            raise ValueError("SHSG v1 ECDSA P-256 signature verification failed")
        sig_info = {
            "publisher_id": sig.publisher_id,
            "pubkey_sha256": sig.pubkey_sha256,
            "sig_offset": manifest.sig_offset,
            "sig_length": manifest.sig_length,
        }
    elif require_signed:
        raise ValueError("Package is unsigned (SHSG v1 signature required)")

    validate_wasm_exports_for_features(
        wasm_payload,
        manifest.optional_features,
        required_features=manifest.required_features,
        check_abi_version=True,
    )
    wasm_max_pages = read_wasm_max_pages(wasm_payload)
    if wasm_max_pages is not None and manifest.requested_mem_mib * 16 < wasm_max_pages:
        raise ValueError(
            f"Manifest requested_mem_mib={manifest.requested_mem_mib} "
            f"({manifest.requested_mem_mib * 16} pages) is smaller than "
            f"Wasm max_pages={wasm_max_pages}"
        )

    result = {
        "package_id": manifest.package_id,
        "app_version": manifest.app_version,
        "format_version": f"{manifest.format_major}.{manifest.format_minor}",
        "required_features": manifest.required_features,
        "optional_features": manifest.optional_features,
        "requested_mem_mib": manifest.requested_mem_mib,
        "pef_length": manifest.pef_length,
        "payload_offset": manifest.payload_offset,
        "payload_length": manifest.payload_length,
        "wasm_length": wasm_len,
        "data_fork_length": len(data_fork),
        "rsrc_fork_length": len(rsrc_fork),
        "pef_sha256": pef_sha.hex(),
        "payload_sha256": payload_sha.hex(),
        "canonical_package_digest": canonical_digest_32.hex(),
        "signed": sig_info is not None,
    }
    if sig_info is not None:
        result.update(sig_info)
    if wasm_max_pages is not None:
        result["wasm_max_pages"] = wasm_max_pages
    if extract_payload:
        result["payload"] = wasm_payload
    return result


def verify_macbinary(
    blob: bytes,
    *,
    extract_payload: bool = False,
    expected_major: int = FORMAT_MAJOR,
    expected_minor: int | None = None,
    require_signed: bool = False,
) -> dict:
    """Verify a packaged MacBinary II .bin file."""
    mb = parse_macbinary(blob, strict_length=True)
    result = verify_forks(
        mb.data_fork,
        mb.rsrc_fork,
        ftype=mb.ftype,
        extract_payload=extract_payload,
        expected_major=expected_major,
        expected_minor=expected_minor,
        require_signed=require_signed,
    )
    result["container"] = "macbinary"
    result["name"] = mb.name
    result["creator"] = mb.fcreator.decode("mac_roman", errors="replace")
    result["bin_sha256"] = hashlib.sha256(blob).hexdigest()
    return result


def read_hfs_volume_info(volume: bytes) -> dict:
    """Extract MDB allocation geometry from a classic HFS volume."""
    if len(volume) < 4096 or volume[1024:1026] != b"BD":
        raise ValueError("Not a valid classic HFS volume")
    dr_nm_al_blks = struct.unpack_from(">H", volume, 1024 + 18)[0]
    dr_al_blk_siz = struct.unpack_from(">I", volume, 1024 + 20)[0]
    dr_al_bl_st = struct.unpack_from(">H", volume, 1024 + 28)[0]
    dr_free_bks = struct.unpack_from(">H", volume, 1024 + 34)[0]
    return {
        "drNmAlBlks": dr_nm_al_blks,
        "drAlBlkSiz": dr_al_blk_siz,
        "drAlBlSt": dr_al_bl_st,
        "drFreeBks": dr_free_bks,
    }


def _extract_hfs_app_forks(volume: bytes, app_name: str | None = None) -> tuple[str, bytes, bytes, bytes]:
    """Extract (name, ftype, data_fork, rsrc_fork) for a contiguous APPL from a clean HFS volume."""
    files = catalog.inventory(volume)
    if app_name is not None:
        if app_name not in files:
            raise ValueError(f"Application {app_name!r} not found in HFS volume (have {sorted(files)})")
        chosen_name = app_name
    else:
        appls = [k for k, (meta, _) in files.items() if meta[4:8] == b"APPL"]
        if len(appls) != 1:
            raise ValueError(f"Expected exactly 1 APPL in HFS volume, found {appls}")
        chosen_name = appls[0]

    meta, _ = files[chosen_name]
    ftype = bytes(meta[4:8])
    m = 1024
    unit = struct.unpack_from(">I", volume, m + 20)[0]
    start = struct.unpack_from(">H", volume, m + 28)[0] * 512

    data_len = struct.unpack_from(">I", meta, 26)[0]
    data_first = struct.unpack_from(">H", meta, 74)[0]
    data_pos = start + data_first * unit
    if data_pos < 0 or data_pos + data_len > len(volume):
        raise ValueError("HFS data fork extent exceeds volume bounds")
    data_fork = bytes(volume[data_pos : data_pos + data_len])

    rsrc_len = struct.unpack_from(">I", meta, 36)[0]
    rsrc_first = struct.unpack_from(">H", meta, 86)[0]
    rsrc_pos = start + rsrc_first * unit
    if rsrc_pos < 0 or rsrc_pos + rsrc_len > len(volume):
        raise ValueError("HFS resource fork extent exceeds volume bounds")
    rsrc_fork = bytes(volume[rsrc_pos : rsrc_pos + rsrc_len])
    return chosen_name, ftype, data_fork, rsrc_fork


def verify_hfs_disc(
    image: bytes,
    *,
    app_name: str | None = None,
    extract_payload: bool = False,
    expected_major: int = FORMAT_MAJOR,
    expected_minor: int | None = None,
    require_signed: bool = False,
) -> dict:
    """Verify a driver-free wrapped HFS .dsk image containing a packaged hybrid APPL."""
    if len(image) < 64 * 512 + 4096:
        raise ValueError("Wrapped HFS image too short")
    if image[0:2] != b"ER" or image[512:514] != b"PM":
        raise ValueError("Missing Apple Driver Descriptor / Partition Map header")
    blk_size, blk_count = struct.unpack_from(">HI", image, 2)
    if blk_size != 512 or blk_count * 512 != len(image):
        raise ValueError("Partition header block geometry mismatch")
    pm_part_start, pm_part_cnt = struct.unpack_from(">II", image, 512 + 8)
    pm_part_type = image[512 + 48 : 512 + 80].split(b"\x00", 1)[0]
    if pm_part_type != b"Apple_HFS" or pm_part_start != 64:
        raise ValueError(f"Unexpected partition entry: type={pm_part_type!r} start={pm_part_start}")
    if pm_part_cnt == 0 or pm_part_start + pm_part_cnt > blk_count:
        raise ValueError(
            f"Partition extent out of bounds: start={pm_part_start} count={pm_part_cnt} total={blk_count}"
        )
    volume = image[pm_part_start * 512 : (pm_part_start + pm_part_cnt) * 512]
    vol_info = read_hfs_volume_info(volume)
    chosen_name, ftype, data_fork, rsrc_fork = _extract_hfs_app_forks(volume, app_name=app_name)
    result = verify_forks(
        data_fork,
        rsrc_fork,
        ftype=ftype,
        extract_payload=extract_payload,
        expected_major=expected_major,
        expected_minor=expected_minor,
        require_signed=require_signed,
    )
    result["container"] = "hfs_dsk"
    result["name"] = chosen_name
    result["dsk_size"] = len(image)
    result["dsk_sha256"] = hashlib.sha256(image).hexdigest()
    result["hfs_geometry"] = vol_info
    return result


def verify_path(
    path: Path,
    *,
    app_name: str | None = None,
    extract_payload: bool = False,
    expected_major: int = FORMAT_MAJOR,
    expected_minor: int | None = None,
    require_signed: bool = False,
) -> dict:
    """Auto-detect MacBinary II .bin vs wrapped HFS .dsk and verify strictly."""
    blob = path.read_bytes()
    if path.suffix.lower() == ".dsk" or (len(blob) >= 514 and blob[:2] == b"ER" and blob[512:514] == b"PM"):
        return verify_hfs_disc(
            blob,
            app_name=app_name,
            extract_payload=extract_payload,
            expected_major=expected_major,
            expected_minor=expected_minor,
            require_signed=require_signed,
        )
    return verify_macbinary(
        blob,
        extract_payload=extract_payload,
        expected_major=expected_major,
        expected_minor=expected_minor,
        require_signed=require_signed,
    )


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("path", type=Path, help="Packaged .bin or wrapped HFS .dsk path")
    parser.add_argument("--app-name", default=None, help="Application name inside HFS image")
    parser.add_argument("--extract-payload", type=Path, default=None, help="Write verified trailing .wasm payload here")
    parser.add_argument("--expected-major", type=int, default=FORMAT_MAJOR)
    parser.add_argument("--expected-minor", type=int, default=None)
    parser.add_argument("--require-signed", action="store_true", help="Fail if package lacks a valid SHSG v1 signature")
    parser.add_argument("--json", action="store_true", help="Print JSON summary")
    args = parser.parse_args()

    result = verify_path(
        args.path,
        app_name=args.app_name,
        extract_payload=args.extract_payload is not None,
        expected_major=args.expected_major,
        expected_minor=args.expected_minor,
        require_signed=args.require_signed,
    )
    if args.extract_payload is not None:
        payload = result.pop("payload")
        args.extract_payload.parent.mkdir(parents=True, exist_ok=True)
        args.extract_payload.write_bytes(payload)
    if args.json:
        print(json.dumps(result, indent=2, sort_keys=True))
    else:
        sig_note = f" signed={result['publisher_id']}" if result["signed"] else ""
        print(
            f"Verified {args.path} ({result['container']}): "
            f"id={result['package_id']} pef={result['pef_length']} "
            f"payload={result['payload_length']} digest={result['canonical_package_digest']}{sig_note}"
        )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
