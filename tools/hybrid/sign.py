"""SHSG v1 ECDSA P-256 publisher signing and verification helper (Hybrid 1.0).

Uses the system `openssl` CLI (zero third-party Python dependencies) and matches
SheepStation's `HybridBroker::parse_shsg_v1` and macOS Security.framework
`kSecKeyAlgorithmECDSASignatureDigestX962SHA256` verification byte-for-byte.
"""
from __future__ import annotations

import argparse
from dataclasses import dataclass
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import struct
import subprocess
import sys
import tempfile

if __package__ in (None, ""):
    sys.path.insert(0, str(Path(__file__).resolve().parents[2]))

from tools.hybrid import (
    FORMAT_MAJOR,
    FORMAT_MINOR,
    MANIFEST_RES_ID,
    MANIFEST_RES_TYPE,
    SIG_ALG_P256_SHA256,
    SIG_HEADER_LEN,
    SIG_MAGIC,
    SIG_MAX_DER_LEN,
    SIG_MAX_PUB_ID_LEN,
    SIG_MAX_TOTAL_LEN,
    SIG_MIN_DER_LEN,
    SIG_MIN_PUB_ID_LEN,
    SIG_MIN_TOTAL_LEN,
    SIG_PUBKEY_LEN,
    SIG_VERSION_1,
)
from tools.hybrid.manifest import (
    HybridManifest,
    canonical_package_digest_bytes,
    decode_manifest,
    encode_manifest,
    wasm_payload_length,
)
from tools.hybrid.rsrc import (
    build_macbinary,
    build_resource_fork,
    get_resource,
    parse_macbinary,
    parse_resource_fork,
    set_resource,
)


SHSG_HEADER_STRUCT = struct.Struct(">4sHHHHHH")
assert SHSG_HEADER_STRUCT.size == SIG_HEADER_LEN

PUBLISHER_ID_RE = re.compile(r"^[a-zA-Z0-9._-]{1,64}$")

# Fixed RFC 5480 ASN.1 DER SubjectPublicKeyInfo prefix for uncompressed EC P-256 (prime256v1) point.
_P256_SPKI_PREFIX = bytes.fromhex(
    "3059301306072a8648ce3d020106082a8648ce3d030107034200"
)
assert len(_P256_SPKI_PREFIX) == 26


@dataclass(frozen=True)
class ShsgSignature:
    version: int
    alg: int
    publisher_id: str
    pubkey: bytes
    der_sig: bytes

    @property
    def pubkey_sha256(self) -> str:
        return hashlib.sha256(self.pubkey).hexdigest()


def _find_openssl() -> str:
    exe = shutil.which("openssl")
    if exe:
        return exe
    for cand in ("/usr/bin/openssl", "/opt/homebrew/bin/openssl"):
        if Path(cand).is_file():
            return cand
    raise RuntimeError("openssl CLI not found in PATH")


def validate_publisher_id(publisher_id: str) -> str:
    if not PUBLISHER_ID_RE.fullmatch(publisher_id):
        raise ValueError(
            f"Invalid publisher_id {publisher_id!r} (expected ^[a-zA-Z0-9._-]{{1,64}}$)"
        )
    return publisher_id


def parse_shsg_v1(block: bytes) -> ShsgSignature:
    """Strictly parse an SHSG v1 signature block (exact mirror of HybridBroker::parse_shsg_v1)."""
    if len(block) < SIG_MIN_TOTAL_LEN or len(block) > SIG_MAX_TOTAL_LEN:
        raise ValueError(
            f"Invalid SHSG block length: {len(block)} (expected {SIG_MIN_TOTAL_LEN}..{SIG_MAX_TOTAL_LEN})"
        )
    magic, version, alg, pub_id_len, pubkey_len, sig_len, reserved = SHSG_HEADER_STRUCT.unpack_from(
        block, 0
    )
    if magic != SIG_MAGIC:
        raise ValueError(f"Invalid SHSG magic: {magic!r}")
    if version != SIG_VERSION_1:
        raise ValueError(f"Unsupported SHSG version: {version}")
    if alg != SIG_ALG_P256_SHA256:
        raise ValueError(f"Unsupported SHSG algorithm: {alg}")
    if reserved != 0:
        raise ValueError(f"Non-zero SHSG reserved field: 0x{reserved:04x}")
    if not (SIG_MIN_PUB_ID_LEN <= pub_id_len <= SIG_MAX_PUB_ID_LEN):
        raise ValueError(f"Invalid SHSG pub_id_len: {pub_id_len}")
    if pubkey_len != SIG_PUBKEY_LEN:
        raise ValueError(f"Invalid SHSG pubkey_len: {pubkey_len} (expected {SIG_PUBKEY_LEN})")
    if not (SIG_MIN_DER_LEN <= sig_len <= SIG_MAX_DER_LEN):
        raise ValueError(f"Invalid SHSG sig_len: {sig_len}")
    expected_len = SIG_HEADER_LEN + pub_id_len + pubkey_len + sig_len
    if expected_len != len(block):
        raise ValueError(
            f"SHSG length mismatch: header declares {expected_len}, block has {len(block)}"
        )

    pos = SIG_HEADER_LEN
    raw_pub_id = block[pos : pos + pub_id_len]
    pos += pub_id_len
    pubkey = bytes(block[pos : pos + pubkey_len])
    pos += pubkey_len
    der_sig = bytes(block[pos : pos + sig_len])

    try:
        publisher_id = raw_pub_id.decode("ascii")
    except UnicodeDecodeError as exc:
        raise ValueError("SHSG publisher_id must be ASCII") from exc
    validate_publisher_id(publisher_id)
    if pubkey[0] != 0x04:
        raise ValueError(f"SHSG pubkey must start with 0x04 (uncompressed X9.63), got 0x{pubkey[0]:02x}")
    return ShsgSignature(
        version=version,
        alg=alg,
        publisher_id=publisher_id,
        pubkey=pubkey,
        der_sig=der_sig,
    )


def build_shsg_v1(publisher_id: str, pubkey_65: bytes, der_sig: bytes) -> bytes:
    """Serialize an SHSG v1 publisher signature block."""
    validate_publisher_id(publisher_id)
    pub_id_bytes = publisher_id.encode("ascii")
    if len(pubkey_65) != SIG_PUBKEY_LEN or pubkey_65[0] != 0x04:
        raise ValueError("pubkey must be 65-byte uncompressed X9.63 P-256 point (0x04 || X || Y)")
    if not (SIG_MIN_DER_LEN <= len(der_sig) <= SIG_MAX_DER_LEN):
        raise ValueError(f"DER signature length out of bounds: {len(der_sig)}")
    hdr = SHSG_HEADER_STRUCT.pack(
        SIG_MAGIC,
        SIG_VERSION_1,
        SIG_ALG_P256_SHA256,
        len(pub_id_bytes),
        len(pubkey_65),
        len(der_sig),
        0,
    )
    return hdr + pub_id_bytes + pubkey_65 + der_sig


def _extract_pubkey_65_from_key_pem(key_pem: Path, *, is_private: bool) -> bytes:
    openssl = _find_openssl()
    cmd = [openssl, "ec"]
    if not is_private:
        cmd.append("-pubin")
    cmd.extend(["-in", str(key_pem), "-pubout", "-conv_form", "uncompressed", "-outform", "DER"])
    proc = subprocess.run(cmd, capture_output=True)
    if proc.returncode != 0:
        raise ValueError(f"Failed to read P-256 public key from {key_pem}: {proc.stderr.decode('utf-8', 'replace').strip()}")
    spki = proc.stdout
    if len(spki) != len(_P256_SPKI_PREFIX) + SIG_PUBKEY_LEN or not spki.startswith(_P256_SPKI_PREFIX):
        raise ValueError(f"Expected uncompressed EC P-256 SubjectPublicKeyInfo DER from {key_pem}")
    pubkey_65 = spki[len(_P256_SPKI_PREFIX) :]
    if pubkey_65[0] != 0x04:
        raise ValueError("Extracted public key is not uncompressed (missing 0x04 prefix)")
    return pubkey_65


def sample_trusted_publisher_entry(
    publisher_id: str,
    pubkey_sha256: str,
    *,
    trust_tier: str = "third_party",
    max_mem_mib: int = 256,
    max_timeout_ms: int = 30000,
    allow_tiles: bool = True,
) -> dict:
    validate_publisher_id(publisher_id)
    return {
        "publisher_id": publisher_id,
        "pubkey_sha256": pubkey_sha256.lower(),
        "trust_tier": trust_tier,
        "max_mem_mib": max_mem_mib,
        "max_timeout_ms": max_timeout_ms,
        "allow_tiles": allow_tiles,
    }


def _write_new_file_exclusive(path: Path, data: bytes, mode: int) -> None:
    """Create a new file exclusively without following symlinks; unlink on write error."""
    flags = os.O_WRONLY | os.O_CREAT | os.O_EXCL | getattr(os, "O_NOFOLLOW", 0)
    fd = os.open(path, flags, mode)
    try:
        os.fchmod(fd, mode)
        with os.fdopen(fd, "wb") as fp:
            fd = -1
            fp.write(data)
    except Exception:
        if fd >= 0:
            os.close(fd)
        try:
            path.unlink(missing_ok=True)
        except OSError:
            pass
        raise


def generate_keypair(
    private_key_out: Path,
    *,
    public_key_out: Path | None = None,
    publisher_id: str = "org.example.publisher",
) -> dict:
    """Generate an ECDSA P-256 (prime256v1) keypair using openssl CLI."""
    openssl = _find_openssl()
    validate_publisher_id(publisher_id)
    private_key_out.parent.mkdir(parents=True, exist_ok=True)
    if public_key_out is not None:
        public_key_out.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="shsg-keygen-") as td:
        os.chmod(td, 0o700)
        tmp_priv = Path(td) / "priv.pem"
        subprocess.run(
            [openssl, "ecparam", "-name", "prime256v1", "-genkey", "-noout", "-out", str(tmp_priv)],
            check=True,
            capture_output=True,
        )
        os.chmod(tmp_priv, 0o600)
        priv_bytes = tmp_priv.read_bytes()
        pub_bytes: bytes | None = None
        if public_key_out is not None:
            tmp_pub = Path(td) / "pub.pem"
            subprocess.run(
                [
                    openssl, "ec", "-in", str(tmp_priv),
                    "-pubout", "-conv_form", "uncompressed", "-out", str(tmp_pub),
                ],
                check=True,
                capture_output=True,
            )
            pub_bytes = tmp_pub.read_bytes()
        pubkey_65 = _extract_pubkey_65_from_key_pem(tmp_priv, is_private=True)

    _write_new_file_exclusive(private_key_out, priv_bytes, 0o600)
    if public_key_out is not None and pub_bytes is not None:
        _write_new_file_exclusive(public_key_out, pub_bytes, 0o644)
    pubkey_sha256 = hashlib.sha256(pubkey_65).hexdigest()
    return {
        "private_key": str(private_key_out),
        "public_key": str(public_key_out) if public_key_out is not None else None,
        "pubkey_sha256": pubkey_sha256,
        "trusted_publishers_entry": sample_trusted_publisher_entry(publisher_id, pubkey_sha256),
    }


def sign_digest_with_key(private_key_pem: Path, canonical_digest_32: bytes) -> tuple[bytes, bytes]:
    """Sign raw 32-byte canonical_package_digest with ECDSA P-256 SHA-256 X9.62 DER."""
    if len(canonical_digest_32) != 32:
        raise ValueError(f"Expected 32-byte raw digest, got {len(canonical_digest_32)}")
    openssl = _find_openssl()
    pubkey_65 = _extract_pubkey_65_from_key_pem(private_key_pem, is_private=True)
    with tempfile.TemporaryDirectory(prefix="shsg-sign-") as td:
        dig_path = Path(td) / "digest.bin"
        sig_path = Path(td) / "sig.der"
        dig_path.write_bytes(canonical_digest_32)
        proc = subprocess.run(
            [
                openssl, "pkeyutl", "-sign",
                "-inkey", str(private_key_pem),
                "-in", str(dig_path),
                "-pkeyopt", "digest:sha256",
                "-out", str(sig_path),
            ],
            capture_output=True,
        )
        if proc.returncode != 0:
            raise ValueError(f"openssl signing failed: {proc.stderr.decode('utf-8', 'replace').strip()}")
        der_sig = sig_path.read_bytes()
    if not (SIG_MIN_DER_LEN <= len(der_sig) <= SIG_MAX_DER_LEN):
        raise ValueError(f"Unexpected DER signature length: {len(der_sig)}")
    return pubkey_65, der_sig


def verify_shsg_v1_signature(sig: ShsgSignature, canonical_digest_32: bytes) -> bool:
    """Verify an SHSG v1 signature over raw 32-byte canonical_package_digest."""
    if len(canonical_digest_32) != 32:
        return False
    if len(sig.pubkey) != SIG_PUBKEY_LEN or sig.pubkey[0] != 0x04 or not sig.der_sig:
        return False
    openssl = _find_openssl()
    spki_der = _P256_SPKI_PREFIX + sig.pubkey
    with tempfile.TemporaryDirectory(prefix="shsg-verify-") as td:
        key_path = Path(td) / "pub.der"
        dig_path = Path(td) / "digest.bin"
        sig_path = Path(td) / "sig.der"
        key_path.write_bytes(spki_der)
        dig_path.write_bytes(canonical_digest_32)
        sig_path.write_bytes(sig.der_sig)
        proc = subprocess.run(
            [
                openssl, "pkeyutl", "-verify",
                "-pubin", "-keyform", "DER", "-inkey", str(key_path),
                "-in", str(dig_path),
                "-sigfile", str(sig_path),
                "-pkeyopt", "digest:sha256",
            ],
            capture_output=True,
        )
    return proc.returncode == 0


def sign_macbinary_bytes(
    blob: bytes,
    *,
    private_key_pem: Path,
    publisher_id: str,
) -> tuple[bytes, dict]:
    """Sign or re-sign a Hybrid 1.0 MacBinary II .bin package with SHSG v1."""
    validate_publisher_id(publisher_id)
    mb = parse_macbinary(blob, strict_length=True)
    if mb.ftype != b"APPL":
        raise ValueError(f"Expected APPL file type, got {mb.ftype!r}")
    map_attrs, entries = parse_resource_fork(mb.rsrc_fork)
    man_entry = get_resource(entries, MANIFEST_RES_TYPE, MANIFEST_RES_ID)
    if man_entry is None:
        raise ValueError("Missing 'ShHM' resource ID 128")
    m = decode_manifest(man_entry.data, expected_major=FORMAT_MAJOR, expected_minor=FORMAT_MINOR)

    wasm_len = wasm_payload_length(m)
    expected_data_len = m.payload_offset + m.payload_length
    if len(mb.data_fork) != expected_data_len:
        raise ValueError(
            f"Data fork length mismatch: got {len(mb.data_fork)}, expected {expected_data_len}"
        )
    pef = mb.data_fork[: m.pef_length]
    pad = mb.data_fork[m.pef_length : m.payload_offset]
    wasm = mb.data_fork[m.payload_offset : m.payload_offset + wasm_len]
    if any(b != 0 for b in pad):
        raise ValueError("Non-zero padding byte between PEF and payload")
    if hashlib.sha256(pef).digest() != m.pef_sha256:
        raise ValueError("PEF SHA-256 mismatch before signing")
    if hashlib.sha256(wasm).digest() != m.payload_sha256:
        raise ValueError("Wasm payload SHA-256 mismatch before signing")

    digest_32 = canonical_package_digest_bytes(
        man_entry.data, expected_major=FORMAT_MAJOR, expected_minor=FORMAT_MINOR
    )
    pubkey_65, der_sig = sign_digest_with_key(private_key_pem, digest_32)
    shsg_block = build_shsg_v1(publisher_id, pubkey_65, der_sig)
    parsed = parse_shsg_v1(shsg_block)
    if not verify_shsg_v1_signature(parsed, digest_32):
        raise RuntimeError("Internal error: newly produced SHSG v1 signature failed verification")

    signed_data_fork = pef + pad + wasm + shsg_block
    signed_manifest = HybridManifest(
        pef_length=m.pef_length,
        payload_offset=m.payload_offset,
        payload_length=wasm_len + len(shsg_block),
        pef_sha256=m.pef_sha256,
        payload_sha256=m.payload_sha256,
        package_id=m.package_id,
        app_version=m.app_version,
        format_major=m.format_major,
        format_minor=m.format_minor,
        header_len=m.header_len,
        flags=m.flags,
        required_features=m.required_features,
        optional_features=m.optional_features,
        min_sdk_major=m.min_sdk_major,
        min_sdk_minor=m.min_sdk_minor,
        min_runtime_major=m.min_runtime_major,
        min_runtime_minor=m.min_runtime_minor,
        module_abi_major=m.module_abi_major,
        module_abi_minor=m.module_abi_minor,
        pef_offset=m.pef_offset,
        requested_mem_mib=m.requested_mem_mib,
        requested_timeout_ms=m.requested_timeout_ms,
        sig_offset=m.payload_offset + wasm_len,
        sig_length=len(shsg_block),
    )
    signed_man_bytes = encode_manifest(
        signed_manifest, expected_major=FORMAT_MAJOR, expected_minor=FORMAT_MINOR
    )
    post_digest = canonical_package_digest_bytes(
        signed_man_bytes, expected_major=FORMAT_MAJOR, expected_minor=FORMAT_MINOR
    )
    if post_digest != digest_32:
        raise RuntimeError("Internal error: canonical_package_digest changed during signing")

    new_entries = set_resource(
        entries,
        MANIFEST_RES_TYPE,
        MANIFEST_RES_ID,
        signed_man_bytes,
        attrs=man_entry.attrs,
        name=man_entry.name,
    )
    signed_rsrc = build_resource_fork(new_entries, map_attrs=map_attrs)
    signed_blob = build_macbinary(
        mb.header,
        name=mb.name,
        data_fork=signed_data_fork,
        rsrc_fork=signed_rsrc,
    )
    info = {
        "package_id": m.package_id,
        "publisher_id": publisher_id,
        "pubkey_sha256": parsed.pubkey_sha256,
        "sig_offset": signed_manifest.sig_offset,
        "sig_length": signed_manifest.sig_length,
        "wasm_length": wasm_len,
        "payload_length": signed_manifest.payload_length,
        "canonical_package_digest": post_digest.hex(),
        "trusted_publishers_entry": sample_trusted_publisher_entry(publisher_id, parsed.pubkey_sha256),
        "bin_sha256": hashlib.sha256(signed_blob).hexdigest(),
    }
    return signed_blob, info


def verify_macbinary_signature(blob: bytes) -> dict:
    """Strictly verify a signed Hybrid 1.0 MacBinary II .bin package (container + SHSG v1)."""
    from tools.hybrid.verify import verify_macbinary

    ver = verify_macbinary(
        blob,
        expected_major=FORMAT_MAJOR,
        expected_minor=FORMAT_MINOR,
        require_signed=True,
    )
    return {
        "valid": True,
        "package_id": ver["package_id"],
        "publisher_id": ver["publisher_id"],
        "pubkey_sha256": ver["pubkey_sha256"],
        "sig_offset": ver["sig_offset"],
        "sig_length": ver["sig_length"],
        "canonical_package_digest": ver["canonical_package_digest"],
        "trusted_publishers_entry": sample_trusted_publisher_entry(
            ver["publisher_id"], ver["pubkey_sha256"]
        ),
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    sub = parser.add_subparsers(dest="cmd", required=True)

    p_gen = sub.add_parser("generate-key", help="Generate an ECDSA P-256 signing keypair")
    p_gen.add_argument("--out", type=Path, required=True, help="Output private key PEM path (mode 0600)")
    p_gen.add_argument("--pub-out", type=Path, default=None, help="Optional public key PEM output path")
    p_gen.add_argument("--publisher-id", default="org.example.publisher")

    p_sign = sub.add_parser("sign", help="Sign (or re-sign) a Hybrid 1.0 MacBinary II .bin package")
    p_sign.add_argument("--input", type=Path, required=True, help="Input .bin package")
    p_sign.add_argument("--output", type=Path, required=True, help="Output signed .bin package")
    p_sign.add_argument("--key", type=Path, required=True, help="Private EC P-256 PEM key")
    p_sign.add_argument("--publisher-id", required=True, help="ASCII publisher ID matching ^[a-zA-Z0-9._-]{1,64}$")
    p_sign.add_argument("--json", action="store_true")

    p_ver = sub.add_parser("verify", help="Verify SHSG v1 signature on a Hybrid 1.0 .bin package")
    p_ver.add_argument("path", type=Path, help="Signed .bin package path")
    p_ver.add_argument("--json", action="store_true")

    p_pub = sub.add_parser("pubkey-info", help="Print pubkey_sha256 and sample trusted_publishers entry")
    p_pub.add_argument("--key", type=Path, required=True, help="Private or public EC P-256 PEM key")
    p_pub.add_argument("--public", action="store_true", help="Treat --key as a public key PEM")
    p_pub.add_argument("--publisher-id", default="org.example.publisher")

    args = parser.parse_args()
    if args.cmd == "generate-key":
        info = generate_keypair(args.out, public_key_out=args.pub_out, publisher_id=args.publisher_id)
        print(json.dumps(info, indent=2, sort_keys=True))
        return 0
    if args.cmd == "sign":
        signed, info = sign_macbinary_bytes(
            args.input.read_bytes(),
            private_key_pem=args.key,
            publisher_id=args.publisher_id,
        )
        args.output.parent.mkdir(parents=True, exist_ok=True)
        args.output.write_bytes(signed)
        if args.json:
            print(json.dumps(info, indent=2, sort_keys=True))
        else:
            print(
                f"Signed {args.output}: publisher={info['publisher_id']} "
                f"pubkey_sha256={info['pubkey_sha256']} sig_len={info['sig_length']} "
                f"digest={info['canonical_package_digest']}"
            )
            print("Sample trusted_publishers entry:")
            print(json.dumps(info["trusted_publishers_entry"], indent=2))
        return 0
    if args.cmd == "verify":
        info = verify_macbinary_signature(args.path.read_bytes())
        if args.json:
            print(json.dumps(info, indent=2, sort_keys=True))
        else:
            print(
                f"SHSG v1 OK {args.path}: publisher={info['publisher_id']} "
                f"pubkey_sha256={info['pubkey_sha256']} digest={info['canonical_package_digest']}"
            )
        return 0
    if args.cmd == "pubkey-info":
        pubkey_65 = _extract_pubkey_65_from_key_pem(args.key, is_private=not args.public)
        pubkey_sha256 = hashlib.sha256(pubkey_65).hexdigest()
        print(json.dumps({
            "pubkey_sha256": pubkey_sha256,
            "trusted_publishers_entry": sample_trusted_publisher_entry(args.publisher_id, pubkey_sha256),
        }, indent=2, sort_keys=True))
        return 0
    return 2


if __name__ == "__main__":
    raise SystemExit(main())
