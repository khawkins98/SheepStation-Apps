"""Codec and validator for the 220-byte 'ShHM' ID 128 hybrid manifest (frozen format 1.0)."""
from __future__ import annotations

from dataclasses import dataclass
import hashlib
import re
import struct

from . import (
    FORMAT_MAJOR,
    FORMAT_MINOR,
    MANIFEST_LEN,
    MODULE_ABI_MAJOR,
    MODULE_ABI_MINOR,
    SIG_MAX_TOTAL_LEN,
    SIG_MIN_TOTAL_LEN,
)


MANIFEST_MAGIC = b"SHM1"
MANIFEST_STRUCT = struct.Struct(">4sHHHHHHHHHHHHIIIIII32s32s64s32sII")
assert MANIFEST_STRUCT.size == MANIFEST_LEN

PACKAGE_ID_RE = re.compile(r"^[a-z0-9][a-z0-9._-]{0,63}$")
APP_VERSION_RE = re.compile(r"^[\x21-\x7e]{1,32}$")

OPTIONAL_FEATURE_VIEWPORT_TILES = 0x0001
OPTIONAL_FEATURE_STREAMS = 0x0002
OPTIONAL_FEATURE_KNOWN_MASK = OPTIONAL_FEATURE_VIEWPORT_TILES | OPTIONAL_FEATURE_STREAMS
FEATURE_SURFACE = 0x0004
FEATURE_V11_KNOWN_MASK = OPTIONAL_FEATURE_KNOWN_MASK | FEATURE_SURFACE


@dataclass(frozen=True)
class HybridManifest:
    pef_length: int
    payload_offset: int
    payload_length: int
    pef_sha256: bytes
    payload_sha256: bytes
    package_id: str
    app_version: str
    format_major: int = FORMAT_MAJOR
    format_minor: int = FORMAT_MINOR
    header_len: int = MANIFEST_LEN
    flags: int = 0
    required_features: int = 0
    optional_features: int = 0
    min_sdk_major: int = FORMAT_MAJOR
    min_sdk_minor: int = FORMAT_MINOR
    min_runtime_major: int = FORMAT_MAJOR
    min_runtime_minor: int = FORMAT_MINOR
    module_abi_major: int = MODULE_ABI_MAJOR
    module_abi_minor: int = MODULE_ABI_MINOR
    pef_offset: int = 0
    requested_mem_mib: int = 16
    requested_timeout_ms: int = 30000
    sig_offset: int = 0
    sig_length: int = 0


def _encode_padded_ascii(value: str, width: int, pattern: re.Pattern[str], label: str) -> bytes:
    if not pattern.fullmatch(value):
        raise ValueError(f"Invalid {label}: {value!r}")
    raw = value.encode("ascii")
    if len(raw) > width:
        raise ValueError(f"{label} exceeds {width} bytes: {value!r}")
    return raw.ljust(width, b"\x00")


def _decode_padded_ascii(raw: bytes, pattern: re.Pattern[str], label: str) -> str:
    nul = raw.find(b"\x00")
    if nul == -1:
        text_bytes = raw
    else:
        if any(b != 0 for b in raw[nul:]):
            raise ValueError(f"Non-zero padding after NUL in {label}")
        text_bytes = raw[:nul]
    try:
        text = text_bytes.decode("ascii")
    except UnicodeDecodeError as exc:
        raise ValueError(f"Non-ASCII bytes in {label}") from exc
    if not pattern.fullmatch(text):
        raise ValueError(f"Invalid {label}: {text!r}")
    return text


def validate_manifest(
    m: HybridManifest,
    *,
    expected_major: int = FORMAT_MAJOR,
    expected_minor: int | None = FORMAT_MINOR,
) -> None:
    """Validate all invariants of a HybridManifest (defaults to frozen format 1.0).

    When expected_minor is None, accept format 1.0 (strict 1.0 feature rules) or
    format 1.1 (additive surface feature bit 0x0004 and required_features mask 0x0007).
    """
    if expected_minor is None:
        if m.format_major != expected_major or m.format_minor not in (0, 1):
            raise ValueError(
                f"Unsupported manifest version: {m.format_major}.{m.format_minor} "
                f"(expected {expected_major}.0 or {expected_major}.1)"
            )
    elif (m.format_major, m.format_minor) != (expected_major, expected_minor):
        raise ValueError(
            f"Unsupported manifest version: {m.format_major}.{m.format_minor} "
            f"(expected {expected_major}.{expected_minor})"
        )
    if m.format_minor == 0:
        if (m.module_abi_major, m.module_abi_minor) != (m.format_major, 0):
            raise ValueError(
                f"Unsupported module_abi version: {m.module_abi_major}.{m.module_abi_minor} "
                f"(expected {m.format_major}.0)"
            )
        if m.header_len != MANIFEST_LEN:
            raise ValueError(f"Invalid manifest header_len: {m.header_len} (expected {MANIFEST_LEN})")
        if m.flags != 0:
            raise ValueError(f"Unsupported manifest flags: 0x{m.flags:04x}")
        if m.required_features != 0:
            raise ValueError(f"Unsupported required_features: 0x{m.required_features:04x}")
        if m.optional_features & ~OPTIONAL_FEATURE_KNOWN_MASK:
            raise ValueError(
                f"Unsupported optional_features: 0x{m.optional_features:04x} "
                f"(known mask 0x{OPTIONAL_FEATURE_KNOWN_MASK:04x})"
            )
    else:
        if (m.module_abi_major, m.module_abi_minor) not in ((m.format_major, 0), (m.format_major, 1)):
            raise ValueError(
                f"Unsupported module_abi version: {m.module_abi_major}.{m.module_abi_minor} "
                f"(expected {m.format_major}.0 or {m.format_major}.1)"
            )
        if m.header_len != MANIFEST_LEN:
            raise ValueError(f"Invalid manifest header_len: {m.header_len} (expected {MANIFEST_LEN})")
        if m.flags != 0:
            raise ValueError(f"Unsupported manifest flags: 0x{m.flags:04x}")
        if m.required_features & ~FEATURE_V11_KNOWN_MASK:
            raise ValueError(
                f"Unsupported required_features: 0x{m.required_features:04x} "
                f"(known mask 0x{FEATURE_V11_KNOWN_MASK:04x})"
            )
        if m.optional_features & ~FEATURE_V11_KNOWN_MASK:
            raise ValueError(
                f"Unsupported optional_features: 0x{m.optional_features:04x} "
                f"(known mask 0x{FEATURE_V11_KNOWN_MASK:04x})"
            )
    if m.requested_mem_mib <= 0:
        raise ValueError(f"requested_mem_mib must be > 0, got {m.requested_mem_mib}")
    if m.requested_timeout_ms <= 0:
        raise ValueError(f"requested_timeout_ms must be > 0, got {m.requested_timeout_ms}")
    if m.pef_offset != 0:
        raise ValueError(f"Invalid pef_offset: {m.pef_offset} (expected 0)")
    if m.pef_length <= 0 or m.pef_length > 0x7FFFFFF8:
        raise ValueError(f"Invalid pef_length: {m.pef_length}")
    expected_payload_off = (m.pef_length + 7) & ~7
    if m.payload_offset != expected_payload_off:
        raise ValueError(
            f"Invalid payload_offset: {m.payload_offset} (expected 8-byte aligned {expected_payload_off})"
        )
    if m.payload_length <= 0 or m.payload_length > 0x7FFFFFFF:
        raise ValueError(f"Invalid payload_length: {m.payload_length}")
    # Classic Mac SetFPos/GetEOF use signed 32-bit offsets.
    if m.payload_offset + m.payload_length > 0x7FFFFFFF:
        raise ValueError("Manifest payload range exceeds signed 32-bit classic Mac fork limit")
    if len(m.pef_sha256) != 32:
        raise ValueError("pef_sha256 must be 32 bytes")
    if len(m.payload_sha256) != 32:
        raise ValueError("payload_sha256 must be 32 bytes")
    if not PACKAGE_ID_RE.fullmatch(m.package_id):
        raise ValueError(f"Invalid package_id: {m.package_id!r}")
    if not APP_VERSION_RE.fullmatch(m.app_version):
        raise ValueError(f"Invalid app_version: {m.app_version!r}")

    if m.sig_length == 0:
        if m.sig_offset != 0:
            raise ValueError(f"sig_offset must be 0 when sig_length is 0, got {m.sig_offset}")
    else:
        if expected_major < 1:
            raise ValueError(
                f"Non-zero signature fields are not supported in format {expected_major}.{expected_minor}"
            )
        if not (SIG_MIN_TOTAL_LEN <= m.sig_length <= SIG_MAX_TOTAL_LEN):
            raise ValueError(
                f"Invalid sig_length: {m.sig_length} (expected {SIG_MIN_TOTAL_LEN}..{SIG_MAX_TOTAL_LEN})"
            )
        if m.sig_offset <= m.payload_offset:
            raise ValueError(
                f"Invalid sig_offset: {m.sig_offset} (must be > payload_offset {m.payload_offset})"
            )
        if m.sig_offset + m.sig_length != m.payload_offset + m.payload_length:
            raise ValueError(
                "Signature block must end at payload_offset + payload_length "
                f"({m.sig_offset + m.sig_length} != {m.payload_offset + m.payload_length})"
            )


def encode_manifest(
    m: HybridManifest,
    *,
    expected_major: int = FORMAT_MAJOR,
    expected_minor: int | None = FORMAT_MINOR,
) -> bytes:
    """Encode a validated HybridManifest to exact 220-byte canonical big-endian wire form."""
    validate_manifest(m, expected_major=expected_major, expected_minor=expected_minor)
    pkg_id_raw = _encode_padded_ascii(m.package_id, 64, PACKAGE_ID_RE, "package_id")
    ver_raw = _encode_padded_ascii(m.app_version, 32, APP_VERSION_RE, "app_version")
    return MANIFEST_STRUCT.pack(
        MANIFEST_MAGIC,
        m.format_major,
        m.format_minor,
        m.header_len,
        m.flags,
        m.required_features,
        m.optional_features,
        m.min_sdk_major,
        m.min_sdk_minor,
        m.min_runtime_major,
        m.min_runtime_minor,
        m.module_abi_major,
        m.module_abi_minor,
        m.pef_offset,
        m.pef_length,
        m.payload_offset,
        m.payload_length,
        m.requested_mem_mib,
        m.requested_timeout_ms,
        m.pef_sha256,
        m.payload_sha256,
        pkg_id_raw,
        ver_raw,
        m.sig_offset,
        m.sig_length,
    )


def decode_manifest(
    raw: bytes,
    *,
    expected_major: int = FORMAT_MAJOR,
    expected_minor: int | None = FORMAT_MINOR,
) -> HybridManifest:
    """Decode and strictly validate a 220-byte 'ShHM' ID 128 manifest."""
    if len(raw) != MANIFEST_LEN:
        raise ValueError(f"Invalid manifest length: {len(raw)} (expected {MANIFEST_LEN})")
    (
        magic,
        format_major,
        format_minor,
        header_len,
        flags,
        required_features,
        optional_features,
        min_sdk_major,
        min_sdk_minor,
        min_runtime_major,
        min_runtime_minor,
        module_abi_major,
        module_abi_minor,
        pef_offset,
        pef_length,
        payload_offset,
        payload_length,
        requested_mem_mib,
        requested_timeout_ms,
        pef_sha256,
        payload_sha256,
        pkg_id_raw,
        ver_raw,
        sig_offset,
        sig_length,
    ) = MANIFEST_STRUCT.unpack(raw)
    if magic != MANIFEST_MAGIC:
        raise ValueError(f"Invalid manifest magic: {magic!r} (expected {MANIFEST_MAGIC!r})")
    package_id = _decode_padded_ascii(pkg_id_raw, PACKAGE_ID_RE, "package_id")
    app_version = _decode_padded_ascii(ver_raw, APP_VERSION_RE, "app_version")
    manifest = HybridManifest(
        format_major=format_major,
        format_minor=format_minor,
        header_len=header_len,
        flags=flags,
        required_features=required_features,
        optional_features=optional_features,
        min_sdk_major=min_sdk_major,
        min_sdk_minor=min_sdk_minor,
        min_runtime_major=min_runtime_major,
        min_runtime_minor=min_runtime_minor,
        module_abi_major=module_abi_major,
        module_abi_minor=module_abi_minor,
        pef_offset=pef_offset,
        pef_length=pef_length,
        payload_offset=payload_offset,
        payload_length=payload_length,
        requested_mem_mib=requested_mem_mib,
        requested_timeout_ms=requested_timeout_ms,
        pef_sha256=bytes(pef_sha256),
        payload_sha256=bytes(payload_sha256),
        package_id=package_id,
        app_version=app_version,
        sig_offset=sig_offset,
        sig_length=sig_length,
    )
    validate_manifest(manifest, expected_major=expected_major, expected_minor=expected_minor)
    return manifest


def wasm_payload_length(m: HybridManifest) -> int:
    """Return length of the .wasm module slice excluding any appended SHSG v1 block."""
    if m.sig_length == 0:
        return m.payload_length
    return m.sig_offset - m.payload_offset


def canonical_package_digest_bytes(
    manifest_bytes: bytes,
    *,
    expected_major: int = FORMAT_MAJOR,
    expected_minor: int | None = FORMAT_MINOR,
) -> bytes:
    """Compute raw 32-byte SHA-256(m212 || pef_sha256 || payload_sha256).

    For non-circular SHSG v1 signing, m212 sets u32_be(m212[40..44]) = wasm_len
    (identical to manifest[0..212] when unsigned, and invariant across re-signing).
    """
    m = decode_manifest(manifest_bytes, expected_major=expected_major, expected_minor=expected_minor)
    m212 = bytearray(manifest_bytes[:212])
    struct.pack_into(">I", m212, 40, wasm_payload_length(m))
    h = hashlib.sha256()
    h.update(m212)
    h.update(m.pef_sha256)
    h.update(m.payload_sha256)
    return h.digest()


def canonical_package_digest(
    manifest_bytes: bytes,
    *,
    expected_major: int = FORMAT_MAJOR,
    expected_minor: int | None = FORMAT_MINOR,
) -> str:
    """Compute lowercase 64-hex canonical package digest."""
    return canonical_package_digest_bytes(
        manifest_bytes,
        expected_major=expected_major,
        expected_minor=expected_minor,
    ).hex()
