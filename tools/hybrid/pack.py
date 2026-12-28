"""Package a classic PPC MacBinary II app with explicit 'cfrg' 0, payload, and 'ShHM' 128 (1.0)."""
from __future__ import annotations

import argparse
import hashlib
from pathlib import Path
import sys

if __package__ in (None, ""):
    sys.path.insert(0, str(Path(__file__).resolve().parents[2]))

from tools.hybrid import (
    CFRG_RES_ID,
    CFRG_RES_TYPE,
    FORMAT_MAJOR,
    FORMAT_MINOR,
    MANIFEST_RES_ID,
    MANIFEST_RES_TYPE,
    MODULE_ABI_MAJOR,
    MODULE_ABI_MINOR,
)
from tools.hybrid.cfrg import patch_cfrg_length
from tools.hybrid.manifest import (
    HybridManifest,
    canonical_package_digest,
    encode_manifest,
)
from tools.hybrid.rsrc import (
    build_macbinary,
    build_resource_fork,
    get_resource,
    parse_macbinary,
    parse_resource_fork,
    set_resource,
)
from tools.hybrid.verify import (
    read_wasm_max_pages,
    validate_wasm_exports_for_features,
)


PEF_HEADER_MAGIC = b"Joy!peffpwpc"
WASM_HEADER = b"\x00asm\x01\x00\x00\x00"


def _encode_uleb128(value: int) -> bytes:
    out = bytearray()
    while True:
        byte = value & 0x7F
        value >>= 7
        if value:
            byte |= 0x80
        out.append(byte)
        if not value:
            break
    return bytes(out)


def _wasm_section(sec_id: int, body: bytes) -> bytes:
    return bytes([sec_id]) + _encode_uleb128(len(body)) + body


def _wasm_vec(items: list[bytes]) -> bytes:
    return _encode_uleb128(len(items)) + b"".join(items)


def _minimal_core_wasm_prefix() -> bytes:
    """Build a minimal valid Hybrid 1.0 core module (feat=0, bounded memory 1..16 pages)."""
    type_sec = _wasm_section(1, _wasm_vec([
        b"\x60\x00\x01\x7f",
        b"\x60\x01\x7f\x01\x7f",
        b"\x60\x02\x7f\x7f\x00",
        b"\x60\x06" + b"\x7f" * 6 + b"\x01\x7f",
    ]))
    func_sec = _wasm_section(3, _wasm_vec([b"\x00", b"\x01", b"\x02", b"\x03", b"\x01"]))
    mem_sec = _wasm_section(5, _wasm_vec([b"\x01\x01\x10"]))
    def _exp(name: str, kind: int, idx: int) -> bytes:
        nb = name.encode("ascii")
        return _encode_uleb128(len(nb)) + nb + bytes([kind]) + _encode_uleb128(idx)
    export_sec = _wasm_section(7, _wasm_vec([
        _exp("memory", 0x02, 0),
        _exp("sh_abi_version", 0x00, 0),
        _exp("sh_alloc", 0x00, 1),
        _exp("sh_free", 0x00, 2),
        _exp("sh_dispatch", 0x00, 3),
        _exp("sh_close", 0x00, 4),
    ]))
    def _body(code: bytes) -> bytes:
        raw = b"\x00" + code + b"\x0b"
        return _encode_uleb128(len(raw)) + raw
    code_sec = _wasm_section(10, _wasm_vec([
        _body(b"\x41\x80\x80\x04"),  # sh_abi_version -> 0x00010000
        _body(b"\x41\x00"),          # sh_alloc -> 0
        _body(b""),                  # sh_free
        _body(b"\x41\x00"),          # sh_dispatch -> 0
        _body(b"\x41\x00"),          # sh_close -> 0
    ]))
    return WASM_HEADER + type_sec + func_sec + mem_sec + export_sec + code_sec


def generate_ladder_payload(size: int, seed: int = 0) -> bytes:
    """Generate a deterministic valid Hybrid 1.0 core Wasm payload of exact byte length."""
    prefix = _minimal_core_wasm_prefix()
    sec_name = b"hybrid-s0-pad"
    name_part = _encode_uleb128(len(sec_name)) + sec_name
    min_size = len(prefix) + 1 + 1 + len(name_part)
    if size < min_size:
        raise ValueError(f"Synthetic ladder payload size must be >= {min_size} bytes, got {size}")
    leb_width = 1
    while True:
        sec_len = size - len(prefix) - 1 - leb_width
        new_width = len(_encode_uleb128(sec_len))
        if new_width == leb_width:
            break
        leb_width = new_width
    fill_len = size - (len(prefix) + 1 + leb_width + len(name_part))
    if fill_len < 0:
        raise ValueError("Payload size too small for Wasm custom section header")

    header = prefix + b"\x00" + _encode_uleb128(sec_len) + name_part
    base_tile = bytearray()
    block_idx = 0
    while len(base_tile) < 65536:
        digest = hashlib.sha256(f"hybrid-s0:{size}:{seed}:{block_idx}".encode("ascii")).digest()
        base_tile += digest
        block_idx += 1
    tile = bytes(base_tile[:65536])

    out = bytearray(size)
    out[: len(header)] = header
    pos = len(header)
    chunk_num = 0
    while pos < size:
        take = min(len(tile), size - pos)
        if chunk_num == 0:
            out[pos : pos + take] = tile[:take]
        else:
            stamped = bytearray(tile[:take])
            stamp = chunk_num.to_bytes(8, "big")
            for k in range(min(8, take)):
                stamped[k] ^= stamp[k]
            out[pos : pos + take] = stamped
        pos += take
        chunk_num += 1
    assert len(out) == size
    return bytes(out)


def pack_hybrid_macbinary(
    input_bin: bytes,
    payload: bytes,
    *,
    package_id: str,
    app_version: str = "1.0.0",
    name: str | None = None,
    format_major: int = FORMAT_MAJOR,
    format_minor: int = FORMAT_MINOR,
    module_abi_major: int = MODULE_ABI_MAJOR,
    module_abi_minor: int = MODULE_ABI_MINOR,
    required_features: int = 0,
    optional_features: int = 0,
    requested_mem_mib: int = 16,
    requested_timeout_ms: int = 30000,
    sign_key: Path | None = None,
    publisher_id: str | None = None,
) -> tuple[bytes, dict]:
    """Package a Retro68 PPC MacBinary II app with trailing payload, 'cfrg' 0, and 'ShHM' 128."""
    mb = parse_macbinary(input_bin, strict_length=False)
    if mb.ftype != b"APPL":
        raise ValueError(f"Expected file type APPL, got {mb.ftype!r}")
    pef = mb.data_fork
    if not pef.startswith(PEF_HEADER_MAGIC):
        raise ValueError("Input data fork is not a PowerPC PEF container")
    if len(payload) == 0:
        raise ValueError("Payload must be non-empty")
    if (sign_key is None) != (publisher_id is None):
        raise ValueError("sign_key and publisher_id must both be provided together")

    validate_wasm_exports_for_features(
        payload,
        optional_features,
        required_features=required_features,
        check_abi_version=True,
    )
    wasm_max_pages = read_wasm_max_pages(payload)
    if wasm_max_pages is not None and requested_mem_mib * 16 < wasm_max_pages:
        raise ValueError(
            f"Manifest requested_mem_mib={requested_mem_mib} "
            f"({requested_mem_mib * 16} pages) is smaller than "
            f"Wasm max_pages={wasm_max_pages}"
        )

    map_attrs, entries = parse_resource_fork(mb.rsrc_fork)
    cfrg_entry = get_resource(entries, CFRG_RES_TYPE, CFRG_RES_ID)
    if cfrg_entry is None:
        raise ValueError("Input resource fork missing 'cfrg' ID 0")

    pef_length = len(pef)
    payload_offset = (pef_length + 7) & ~7
    pad_bytes = b"\x00" * (payload_offset - pef_length)
    data_fork = pef + pad_bytes + payload

    pef_sha256 = hashlib.sha256(pef).digest()
    payload_sha256 = hashlib.sha256(payload).digest()

    manifest = HybridManifest(
        pef_length=pef_length,
        payload_offset=payload_offset,
        payload_length=len(payload),
        pef_sha256=pef_sha256,
        payload_sha256=payload_sha256,
        package_id=package_id,
        app_version=app_version,
        format_major=format_major,
        format_minor=format_minor,
        min_sdk_major=format_major,
        min_sdk_minor=format_minor,
        min_runtime_major=format_major,
        min_runtime_minor=format_minor,
        module_abi_major=module_abi_major,
        module_abi_minor=module_abi_minor,
        required_features=required_features,
        optional_features=optional_features,
        requested_mem_mib=requested_mem_mib,
        requested_timeout_ms=requested_timeout_ms,
    )
    manifest_bytes = encode_manifest(
        manifest, expected_major=format_major, expected_minor=format_minor
    )

    patched_cfrg = patch_cfrg_length(cfrg_entry.data, pef_length)
    entries = set_resource(
        entries,
        CFRG_RES_TYPE,
        CFRG_RES_ID,
        patched_cfrg,
        attrs=cfrg_entry.attrs,
        name=cfrg_entry.name,
    )
    entries = set_resource(
        entries,
        MANIFEST_RES_TYPE,
        MANIFEST_RES_ID,
        manifest_bytes,
        attrs=0,
        name=None,
    )
    rsrc_fork = build_resource_fork(entries, map_attrs=map_attrs)
    packaged = build_macbinary(
        mb.header,
        name=name or mb.name,
        data_fork=data_fork,
        rsrc_fork=rsrc_fork,
    )
    info = {
        "name": name or mb.name,
        "package_id": package_id,
        "app_version": app_version,
        "pef_length": pef_length,
        "payload_offset": payload_offset,
        "payload_length": len(payload),
        "wasm_length": len(payload),
        "pad_length": len(pad_bytes),
        "data_fork_length": len(data_fork),
        "rsrc_fork_length": len(rsrc_fork),
        "pef_sha256": pef_sha256.hex(),
        "payload_sha256": payload_sha256.hex(),
        "canonical_package_digest": canonical_package_digest(
            manifest_bytes, expected_major=format_major, expected_minor=format_minor
        ),
        "signed": False,
        "bin_sha256": hashlib.sha256(packaged).hexdigest(),
    }
    if sign_key is not None and publisher_id is not None:
        from tools.hybrid.sign import sign_macbinary_bytes

        packaged, sig_info = sign_macbinary_bytes(
            packaged, private_key_pem=sign_key, publisher_id=publisher_id
        )
        info.update({
            "signed": True,
            "publisher_id": sig_info["publisher_id"],
            "pubkey_sha256": sig_info["pubkey_sha256"],
            "sig_offset": sig_info["sig_offset"],
            "sig_length": sig_info["sig_length"],
            "payload_length": sig_info["payload_length"],
            "data_fork_length": payload_offset + sig_info["payload_length"],
            "bin_sha256": sig_info["bin_sha256"],
        })
    return packaged, info


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--input", type=Path, required=True, help="Input Retro68 MacBinary II .bin")
    parser.add_argument("--output", type=Path, required=True, help="Output packaged MacBinary II .bin")
    src = parser.add_mutually_exclusive_group(required=True)
    src.add_argument("--payload", type=Path, help="Trailing payload file (.wasm or binary)")
    src.add_argument("--synthetic-size", type=int, help="Generate deterministic Wasm-headered payload of this byte size")
    parser.add_argument("--seed", type=int, default=0, help="Seed for synthetic payload generator")
    parser.add_argument("--package-id", required=True, help="Package ID matching ^[a-z0-9][a-z0-9._-]{0,63}$")
    parser.add_argument("--app-version", default="1.0.0")
    parser.add_argument("--format-major", type=int, default=FORMAT_MAJOR)
    parser.add_argument("--format-minor", type=int, default=None)
    parser.add_argument("--name", default=None, help="Override classic Mac filename")
    parser.add_argument("--required-features", type=int, default=0)
    parser.add_argument("--optional-features", type=int, default=0)
    parser.add_argument("--requested-mem-mib", type=int, default=16)
    parser.add_argument("--requested-timeout-ms", type=int, default=30000)
    parser.add_argument("--sign-key", type=Path, default=None, help="Optional EC P-256 private key PEM for SHSG v1")
    parser.add_argument("--publisher-id", default=None, help="Publisher ID for --sign-key")
    args = parser.parse_args()

    fmt_minor = args.format_minor
    if fmt_minor is None:
        fmt_minor = 1 if (args.required_features != 0 or (args.optional_features & 0x04)) else FORMAT_MINOR

    payload = (
        args.payload.read_bytes()
        if args.payload is not None
        else generate_ladder_payload(args.synthetic_size, seed=args.seed)
    )
    packaged, info = pack_hybrid_macbinary(
        args.input.read_bytes(),
        payload,
        package_id=args.package_id,
        app_version=args.app_version,
        name=args.name,
        format_major=args.format_major,
        format_minor=fmt_minor,
        module_abi_major=args.format_major,
        module_abi_minor=fmt_minor,
        required_features=args.required_features,
        optional_features=args.optional_features,
        requested_mem_mib=args.requested_mem_mib,
        requested_timeout_ms=args.requested_timeout_ms,
        sign_key=args.sign_key,
        publisher_id=args.publisher_id,
    )
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_bytes(packaged)
    sig_note = f" signed={info['publisher_id']}" if info["signed"] else ""
    print(
        f"Packed {args.output}: pef={info['pef_length']} payload={info['payload_length']} "
        f"digest={info['canonical_package_digest']}{sig_note}"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
