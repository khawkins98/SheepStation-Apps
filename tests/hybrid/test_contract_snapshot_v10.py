"""Offline conformance tests against the pinned SheepStation 1.0 contract snapshot."""
from __future__ import annotations

import hashlib
import json
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]
if str(ROOT) not in sys.path:
    sys.path.insert(0, str(ROOT))

from tools.hybrid import (
    CFRG_RES_ID,
    CFRG_RES_TYPE,
    FEAT_KNOWN_MASK,
    MANIFEST_LEN,
    MANIFEST_RES_ID,
    MANIFEST_RES_TYPE,
    MAX_STREAM_META_BYTES,
)
from tools.hybrid.cfrg import verify_cfrg
from tools.hybrid.manifest import (
    canonical_package_digest,
    canonical_package_digest_bytes,
    decode_manifest,
)
from tools.hybrid.pack import pack_hybrid_macbinary
from tools.hybrid.rsrc import (
    build_macbinary,
    build_resource_fork,
    get_resource,
    parse_macbinary,
    parse_resource_fork,
    set_resource,
)
from tools.hybrid.sign import (
    generate_keypair,
    parse_shsg_v1,
    sign_macbinary_bytes,
    verify_macbinary_signature,
    verify_shsg_v1_signature,
)
from tools.hybrid.verify import validate_wasm_exports_for_features, verify_macbinary

SNAPSHOT_DIR = ROOT / "tests" / "hybrid" / "contracts_v1_0"
PIN_PATH = SNAPSHOT_DIR / "PIN.json"
SPECS_DIR = SNAPSHOT_DIR / "specs"
FIXTURES_DIR = SNAPSHOT_DIR / "fixtures"

EXPECTED_SOURCE_COMMIT = "f1415d179eb13e0864ce5209fe4dfff08f188ac9"
EXPECTED_MANIFEST_SHA256 = "2ff7580ac29e710f04ce3a5a2eb44671474a722c5a4aa797602fa48e3bf56e68"
EXPECTED_SNAPSHOT_SHA256 = "1186d5d84d712d6cbf6326678661f9c457df9451a22aff445c4ec7f11de1bf78"

EXPECTED_ERROR_CODES = {
    "DISABLED": 1,
    "BAD_VERSION": 2,
    "MALFORMED": 3,
    "STALE_EPOCH": 4,
    "STALE_SESSION": 5,
    "BUSY": 6,
    "OVERFLOW": 7,
    "UNAPPROVED": 8,
    "FORBIDDEN_MEM": 9,
    "TIMEOUT": 10,
    "CANCELLED": 11,
    "INTERNAL": 12,
    "REVOKED": 13,
    "PENDING_APPROVAL": 14,
    "STALE_REV": 15,
    "WORKER_TRAP": 16,
    "WORKER_EXITED": 17,
    "QUOTA_EXCEEDED": 18,
    "NO_DATA": 19,
}

EXPECTED_EVENT_KINDS = {
    "JOB_REPLY": 1,
    "JOB_ERROR": 2,
    "TILE_FRAME": 3,
    "STREAM_CREDIT": 4,
    "STREAM_CHUNK": 5,
    "OPEN_READY": 6,
    "SESSION_CLOSED": 7,
}

EXPECTED_EXPORT_COUNTS = {"0": 6, "1": 7, "2": 8, "3": 9}
MOCK_PEF_PREFIX = b"SHMOCKPEF-V10-PAYLOAD"


def _sha256_file(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def _load_pin_and_manifest() -> tuple[dict, dict]:
    pin = json.loads(PIN_PATH.read_text(encoding="utf-8"))
    manifest_path = SNAPSHOT_DIR / pin["manifest_file"]
    manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
    return pin, manifest


def _compute_snapshot_sha256(manifest: dict) -> str:
    canonical = json.dumps(
        {
            "schema": manifest["schema"],
            "contracts": manifest["contracts"],
            "pinned_constants": manifest["pinned_constants"],
            "documents": manifest["documents"],
            "fixtures": manifest["fixtures"],
        },
        sort_keys=True,
        separators=(",", ":"),
    )
    return hashlib.sha256(canonical.encode("utf-8")).hexdigest()


def _uleb(data: bytes, pos: int, end: int) -> tuple[int, int]:
    val = 0
    shift = 0
    while True:
        if pos >= end:
            raise ValueError("truncated uleb")
        b = data[pos]
        pos += 1
        val |= (b & 0x7F) << shift
        if (b & 0x80) == 0:
            return val, pos
        shift += 7


def _validate_wasm_full(wasm_bytes: bytes) -> str:
    """Classify a v1.0 module fixture as valid, malformed, or unsupported_version."""
    if len(wasm_bytes) < 8 or wasm_bytes[:8] != b"\x00asm\x01\x00\x00\x00":
        return "malformed"
    pos = 8
    end = len(wasm_bytes)
    types: list[tuple[int, int]] = []
    func_types: list[int] = []
    exports: dict[str, tuple[int, int]] = {}
    has_bounded_mem = False
    abi_val: int | None = None

    while pos < end:
        sec_id = wasm_bytes[pos]
        pos += 1
        try:
            sec_len, pos = _uleb(wasm_bytes, pos, end)
        except ValueError:
            return "malformed"
        sec_end = pos + sec_len
        if sec_end > end:
            return "malformed"
        if sec_id == 1:
            cnt, p = _uleb(wasm_bytes, pos, sec_end)
            for _ in range(cnt):
                if p >= sec_end or wasm_bytes[p] != 0x60:
                    return "malformed"
                p += 1
                np, p = _uleb(wasm_bytes, p, sec_end)
                p += np
                nr, p = _uleb(wasm_bytes, p, sec_end)
                p += nr
                types.append((np, nr))
        elif sec_id == 2:
            cnt, _ = _uleb(wasm_bytes, pos, sec_end)
            if cnt != 0:
                return "malformed"
        elif sec_id == 3:
            cnt, p = _uleb(wasm_bytes, pos, sec_end)
            for _ in range(cnt):
                tidx, p = _uleb(wasm_bytes, p, sec_end)
                func_types.append(tidx)
        elif sec_id == 5:
            cnt, p = _uleb(wasm_bytes, pos, sec_end)
            for _ in range(cnt):
                flags = wasm_bytes[p]
                p += 1
                min_p, p = _uleb(wasm_bytes, p, sec_end)
                if (flags & 1) == 0:
                    return "malformed"
                max_p, p = _uleb(wasm_bytes, p, sec_end)
                if max_p == 0 or max_p < min_p:
                    return "malformed"
                has_bounded_mem = True
        elif sec_id == 7:
            cnt, p = _uleb(wasm_bytes, pos, sec_end)
            for _ in range(cnt):
                nlen, p = _uleb(wasm_bytes, p, sec_end)
                name = wasm_bytes[p : p + nlen].decode("utf-8")
                p += nlen
                kind = wasm_bytes[p]
                p += 1
                idx, p = _uleb(wasm_bytes, p, sec_end)
                exports[name] = (kind, idx)
        elif sec_id == 8:
            return "malformed"
        elif sec_id == 10:
            cnt, p = _uleb(wasm_bytes, pos, sec_end)
            if cnt > 0:
                blen, p = _uleb(wasm_bytes, p, sec_end)
                body = wasm_bytes[p : p + blen]
                if len(body) >= 4 and body[0] == 0x00 and body[1] == 0x41 and body[-1] == 0x0B:
                    abi_val, q = _uleb(body, 2, len(body) - 1)
                    if q != len(body) - 1:
                        abi_val = None
        pos = sec_end

    if not has_bounded_mem:
        return "malformed"
    core = {"memory", "sh_abi_version", "sh_alloc", "sh_free", "sh_dispatch", "sh_close"}
    if not core.issubset(exports.keys()):
        return "malformed"
    if exports["memory"][0] != 2:
        return "malformed"

    has_tile = "sh_render_tile" in exports
    has_commit = "sh_stream_commit" in exports
    has_export = "sh_stream_export" in exports
    if has_commit != has_export:
        return "malformed"

    feat = (1 if has_tile else 0) | (2 if has_commit else 0)
    try:
        validate_wasm_exports_for_features(wasm_bytes, feat)
    except ValueError:
        return "malformed"

    if has_commit:
        ct = types[func_types[exports["sh_stream_commit"][1]]]
        et = types[func_types[exports["sh_stream_export"][1]]]
        if ct != (8, 1) or et != (5, 1):
            return "malformed"
    if abi_val != 0x00010000:
        return "unsupported_version"
    return "valid"


class ContractSnapshotV10IntegrityTests(unittest.TestCase):
    def test_pin_manifest_and_snapshot_digests(self) -> None:
        pin, manifest = _load_pin_and_manifest()
        self.assertEqual(pin["source_repo"], "SheepStation")
        self.assertEqual(pin["source_commit"], EXPECTED_SOURCE_COMMIT)
        self.assertEqual(
            pin["contracts"],
            {"package_format": "1.0", "guest_protocol": "1.0", "module_abi": "1.0"},
        )
        manifest_path = SNAPSHOT_DIR / pin["manifest_file"]
        self.assertEqual(_sha256_file(manifest_path), EXPECTED_MANIFEST_SHA256)
        self.assertEqual(pin["manifest_sha256"], EXPECTED_MANIFEST_SHA256)
        computed = _compute_snapshot_sha256(manifest)
        self.assertEqual(computed, EXPECTED_SNAPSHOT_SHA256)
        self.assertEqual(pin["snapshot_sha256"], EXPECTED_SNAPSHOT_SHA256)
        self.assertEqual(manifest["snapshot_sha256"], EXPECTED_SNAPSHOT_SHA256)

        pc = manifest["pinned_constants"]
        self.assertEqual(pc["v10_proto_value"], "0x53480100")
        self.assertEqual(pc["v10_caps_value"], "0x4859000f")
        self.assertEqual(pc["v10_check_value"], "0x4879496d")
        self.assertEqual(pc["module_abi_version"], "0x00010000")
        self.assertEqual(pc["max_stream_meta_bytes"], MAX_STREAM_META_BYTES)
        self.assertEqual(pc["optional_features"], {"VIEWPORT_TILES": 1, "STREAMS": 2})
        self.assertEqual(pc["export_counts_by_feature_mask"], EXPECTED_EXPORT_COUNTS)
        self.assertEqual(pc["error_codes"], EXPECTED_ERROR_CODES)
        self.assertEqual(pc["poll_event_kinds"], EXPECTED_EVENT_KINDS)
        self.assertEqual(pc["shsg_header_bytes"], 16)
        self.assertEqual(pc["shsg_pubkey_bytes"], 65)
        self.assertEqual(pc["shsg_version"], 1)
        self.assertEqual(pc["shsg_alg_p256_sha256"], 1)

    def test_all_docs_and_74_fixtures_hashes_and_counts(self) -> None:
        _, manifest = _load_pin_and_manifest()
        self.assertEqual(
            manifest["counts"],
            {"total": 74, "valid": 27, "malformed": 42, "unsupported_version": 5},
        )
        for doc in manifest["documents"]:
            p = SPECS_DIR / Path(doc["path"]).name
            self.assertTrue(p.is_file(), f"Missing spec doc {p}")
            self.assertEqual(p.stat().st_size, doc["bytes"])
            self.assertEqual(_sha256_file(p), doc["sha256"])

        fixtures = manifest["fixtures"]
        self.assertEqual(len(fixtures), 74)
        counts: dict[str, int] = {}
        for fx in fixtures:
            p = FIXTURES_DIR / fx["path"]
            self.assertTrue(p.is_file(), f"Missing fixture {p}")
            self.assertEqual(p.stat().st_size, fx["bytes"])
            self.assertEqual(_sha256_file(p), fx["sha256"])
            cls = fx["classification"]
            counts[cls] = counts.get(cls, 0) + 1
        self.assertEqual(counts, {"valid": 27, "malformed": 42, "unsupported_version": 5})


class PackageAndShsgFixtureV10Tests(unittest.TestCase):
    def test_all_24_package_and_shsg_fixtures(self) -> None:
        _, manifest = _load_pin_and_manifest()
        pkg_fixtures = [f for f in manifest["fixtures"] if f["category"] == "package"]
        self.assertEqual(len(pkg_fixtures), 24)

        data_fork = (FIXTURES_DIR / "package" / "pkg_valid_data_fork.bin").read_bytes()
        self.assertTrue(data_fork.startswith(MOCK_PEF_PREFIX))
        actual_pef_sha = hashlib.sha256(data_fork[: len(MOCK_PEF_PREFIX)]).digest()
        actual_pay_sha = hashlib.sha256(data_fork[24:]).digest()

        shsg_count = 0
        for fx in pkg_fixtures:
            name = Path(fx["path"]).name
            raw = (FIXTURES_DIR / fx["path"]).read_bytes()
            with self.subTest(fixture=name):
                if name == "cfrg_valid.bin":
                    verify_cfrg(raw, len(MOCK_PEF_PREFIX))
                elif name == "cfrg_kwholefork_invalid.bin":
                    with self.assertRaises(ValueError):
                        verify_cfrg(raw, len(MOCK_PEF_PREFIX))
                elif name in ("manifest_valid.bin", "manifest_valid_streams.bin"):
                    m = decode_manifest(raw)
                    self.assertEqual((m.format_major, m.format_minor), (1, 0))
                    self.assertEqual((m.module_abi_major, m.module_abi_minor), (1, 0))
                    self.assertEqual(len(canonical_package_digest(raw)), 64)
                    if name == "manifest_valid_streams.bin":
                        self.assertEqual(m.optional_features, 0x0002)
                elif name == "manifest_payload_digest_mismatch.bin":
                    m = decode_manifest(raw)
                    self.assertNotEqual(m.payload_sha256, actual_pay_sha)
                elif name == "manifest_pef_digest_mismatch.bin":
                    m = decode_manifest(raw)
                    self.assertNotEqual(m.pef_sha256, actual_pef_sha)
                elif name.startswith("manifest_"):
                    with self.assertRaises(ValueError):
                        decode_manifest(raw)
                elif name == "shsg_valid_framing.bin":
                    shsg_count += 1
                    sig = parse_shsg_v1(raw)
                    self.assertEqual(sig.version, 1)
                    self.assertEqual(sig.alg, 1)
                    self.assertEqual(len(sig.pubkey), 65)
                elif name.startswith("shsg_"):
                    shsg_count += 1
                    with self.assertRaises(ValueError):
                        parse_shsg_v1(raw)
                elif name == "pkg_valid_data_fork.bin":
                    self.assertEqual(len(raw), 176)
                    self.assertEqual(raw[len(MOCK_PEF_PREFIX) : 24], b"\x00\x00\x00")
                elif name == "pkg_valid_macbinary.bin":
                    mb = parse_macbinary(raw, strict_length=True)
                    self.assertEqual(mb.ftype, b"APPL")
                    _, entries = parse_resource_fork(mb.rsrc_fork)
                    man = get_resource(entries, MANIFEST_RES_TYPE, MANIFEST_RES_ID)
                    self.assertIsNotNone(man)
                    assert man is not None
                    m = decode_manifest(man.data)
                    cfrg = get_resource(entries, CFRG_RES_TYPE, CFRG_RES_ID)
                    self.assertIsNotNone(cfrg)
                    assert cfrg is not None
                    verify_cfrg(cfrg.data, m.pef_length)
                    self.assertEqual(len(mb.data_fork), m.payload_offset + m.payload_length)
                elif name.startswith("pkg_macbinary_"):
                    with self.assertRaises(ValueError):
                        verify_macbinary(raw)
        self.assertEqual(shsg_count, 6)

    def test_ephemeral_shsg_v1_sign_verify_and_resign_invariant(self) -> None:
        # Use a real Joy!peffpwpc header + non-8-byte-aligned length so padding is non-empty.
        pef = b"Joy!peffpwpc" + b"\x11" * 69  # 81 bytes -> 7 zero pad bytes to offset 88
        name_b = b"SignedApp"
        member_size = (42 + 1 + len(name_b) + 3) & ~3
        cfrg_hdr = struct.pack(">IIIIIIII", 0, 0, 1, 0, 0, 0, 0, 1)
        cfrg_mem = struct.pack(
            ">4sIIIIhBBIIIHHH",
            b"pwpc", 0, 0, 0, 0, 0, 1, 1, 0, 0, 0, 0, 0, member_size,
        ) + bytes([len(name_b)]) + name_b
        cfrg = cfrg_hdr + cfrg_mem.ljust(member_size, b"\x00")
        rsrc = build_resource_fork(set_resource([], CFRG_RES_TYPE, CFRG_RES_ID, cfrg))
        hdr = bytearray(128)
        hdr[65:69] = b"APPL"
        hdr[69:73] = b"SgAp"
        base_mb = build_macbinary(bytes(hdr), name="SignedApp", data_fork=pef, rsrc_fork=rsrc)
        wasm = (FIXTURES_DIR / "module" / "valid_feat0_core.wasm").read_bytes()
        unsigned_mb, uinfo = pack_hybrid_macbinary(
            base_mb, wasm, package_id="org.example.signedapp", app_version="1.0.0"
        )
        unsigned_digest = uinfo["canonical_package_digest"]

        with tempfile.TemporaryDirectory(prefix="shsg-test-") as td:
            key1 = Path(td) / "pub1.pem"
            key2 = Path(td) / "pub2.pem"
            gen1 = generate_keypair(key1, publisher_id="org.example.Pub_1")
            self.assertEqual(key1.stat().st_mode & 0o777, 0o600)
            # Exclusive key creation refuses overwrite and symlink following.
            with self.assertRaises(FileExistsError):
                generate_keypair(key1, publisher_id="org.example.Pub_1")
            sym_path = Path(td) / "sym.pem"
            sym_path.symlink_to(Path(td) / "target.pem")
            with self.assertRaises(OSError):
                generate_keypair(sym_path, publisher_id="org.example.Pub_1")

            generate_keypair(key2, publisher_id="org.example.Pub_2")

            signed1, info1 = sign_macbinary_bytes(
                unsigned_mb, private_key_pem=key1, publisher_id="org.example.Pub_1"
            )
            self.assertEqual(info1["canonical_package_digest"], unsigned_digest)
            self.assertEqual(info1["pubkey_sha256"], gen1["pubkey_sha256"])

            ver1 = verify_macbinary_signature(signed1)
            self.assertTrue(ver1["valid"])
            self.assertEqual(ver1["publisher_id"], "org.example.Pub_1")
            self.assertEqual(ver1["canonical_package_digest"], unsigned_digest)

            # Re-signing replaces the old SHSG block and preserves canonical_package_digest.
            signed2, info2 = sign_macbinary_bytes(
                signed1, private_key_pem=key2, publisher_id="org.example.Pub_2"
            )
            self.assertEqual(info2["canonical_package_digest"], unsigned_digest)
            self.assertNotEqual(info2["pubkey_sha256"], info1["pubkey_sha256"])
            ver2 = verify_macbinary_signature(signed2)
            self.assertTrue(ver2["valid"])
            self.assertEqual(ver2["publisher_id"], "org.example.Pub_2")

            # Tampering a single signature byte fails verification.
            s2_mb = parse_macbinary(signed2, strict_length=True)
            s2_man = get_resource(parse_resource_fork(s2_mb.rsrc_fork)[1], MANIFEST_RES_TYPE, MANIFEST_RES_ID)
            assert s2_man is not None
            s2_m = decode_manifest(s2_man.data)
            tampered_shsg = bytearray(s2_mb.data_fork[s2_m.sig_offset : s2_m.sig_offset + s2_m.sig_length])
            tampered_shsg[-1] ^= 0x01
            parsed_bad = parse_shsg_v1(bytes(tampered_shsg))
            self.assertFalse(verify_shsg_v1_signature(parsed_bad, canonical_package_digest_bytes(s2_man.data)))

            # sign.py verify must reject trailing unindexed bytes in data_fork.
            trailing_mb = build_macbinary(
                s2_mb.header,
                name=s2_mb.name,
                data_fork=s2_mb.data_fork + b"\x00",
                rsrc_fork=s2_mb.rsrc_fork,
            )
            with self.assertRaisesRegex(ValueError, "Data fork length mismatch"):
                verify_macbinary_signature(trailing_mb)

            # sign.py verify must reject non-zero padding between PEF and payload.
            bad_pad_data = bytearray(s2_mb.data_fork)
            self.assertGreater(s2_m.payload_offset, s2_m.pef_length)
            bad_pad_data[s2_m.pef_length] = 0xAA
            bad_pad_mb = build_macbinary(
                s2_mb.header,
                name=s2_mb.name,
                data_fork=bytes(bad_pad_data),
                rsrc_fork=s2_mb.rsrc_fork,
            )
            with self.assertRaisesRegex(ValueError, "Non-zero padding byte"):
                verify_macbinary_signature(bad_pad_mb)


class WireAndSheepHybridCrossCheckV10Tests(unittest.TestCase):
    def test_all_wire_and_manifest_fixtures_against_sheephybrid_c(self) -> None:
        _, manifest = _load_pin_and_manifest()
        wire_fixtures = [f for f in manifest["fixtures"] if f["category"] == "wire"]
        self.assertEqual(len(wire_fixtures), 35)

        harness = r"""
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "SheepHybrid.h"

static void emit(const char *tag, const uint8_t *pstr) {
    uint8_t n = pstr[0];
    printf("%s:%u:", tag, (unsigned)n);
    for (unsigned i = 0; i < n; i++) {
        printf("%02x", pstr[1 + i]);
    }
    putchar('\n');
}

static uint8_t *read_all(const char *path, size_t *out_len) {
    FILE *fp = fopen(path, "rb");
    long sz;
    uint8_t *buf;
    if (!fp) return NULL;
    fseek(fp, 0, SEEK_END);
    sz = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    buf = (uint8_t *)malloc(sz > 0 ? (size_t)sz : 1u);
    if (!buf) { fclose(fp); return NULL; }
    *out_len = (sz > 0) ? fread(buf, 1, (size_t)sz, fp) : 0u;
    fclose(fp);
    return buf;
}

int main(int argc, char **argv) {
    if (argc >= 2 && strcmp(argv[1], "encode") == 0) {
        uint8_t buf[1 + 255];
        if (!SheepHybridSelftestDiscoveryGate()) {
            fprintf(stderr, "discovery gate selftest failed\n");
            return 1;
        }
        SheepHybridEncodeHello(buf, 0u);
        emit("hello", buf);
        SheepHybridEncodeOpenBegin(buf, 1u, 0u, 0x00100000u, 220u, 21u, 152u);
        emit("open_begin", buf);
        SheepHybridEncodeOpenChunk(buf, 1u, 7u, 3u, 0u, 1u, 0u, 0x00101000u, 4096u);
        emit("open_chunk", buf);
        SheepHybridEncodeOpenCommit(buf, 1u, 7u, 3u, 0u);
        emit("open_commit", buf);
        SheepHybridEncodeSubmit(buf, 1u, 7u, 3u, 42u, 1u, 5u, 0x00001001u, 0x00102000u, 64u);
        emit("submit", buf);
        SheepHybridEncodePoll(buf, 1u, 7u, 3u, 0u, 0x00110000u, 262144u);
        emit("poll", buf);
        SheepHybridEncodeStreamBegin(buf, 1u, 7u, 3u, 0u, 1u, 0u, 1u, 65536u, 0x00103000u, 32u);
        emit("stream_begin", buf);
        SheepHybridEncodeStreamBegin(buf, 1u, 7u, 3u, 0u, 1u, 1u, 1u, 0u, 0x00103000u, 32u);
        emit("stream_begin_download", buf);
        SheepHybridEncodeStreamChunk(buf, 1u, 7u, 3u, 0u, 0u, 9u, 0u, 0x00104000u, 32768u);
        emit("stream_chunk", buf);
        SheepHybridEncodeStreamChunk(buf, 1u, 7u, 3u, 0u, 1u, 9u, 2u, 0u, 0u);
        emit("stream_chunk_download_credit", buf);
        SheepHybridEncodeStreamCommit(buf, 1u, 7u, 3u, 0u, 1u, 0u, 9u, 0x00105000u);
        emit("stream_commit", buf);
        SheepHybridEncodeStreamCommit(buf, 1u, 7u, 3u, 0u, 1u, 1u, 9u, 0x00105000u);
        emit("stream_commit_download", buf);
        SheepHybridEncodeViewportOpen(buf, 1u, 7u, 3u, 0u, 800u, 600u, 256u, 2u);
        emit("viewport_open", buf);
        SheepHybridEncodeTileAck(buf, 1u, 7u, 3u, 0u, 11u, 2u);
        emit("tile_ack", buf);
        SheepHybridEncodeCancel(buf, 1u, 7u, 3u, 0u, 42u);
        emit("cancel", buf);
        SheepHybridEncodeClose(buf, 1u, 7u, 3u, 0u);
        emit("close", buf);
        SheepHybridEncodeRenderTile(buf, 1u, 7u, 3u, 11u, 77u, 1u, 0, 0, 256u, 256u);
        emit("render_tile", buf);
        printf("err_max:%u\n", (unsigned)SH_ERR_NO_DATA);
        printf("evt_max:%u\n", (unsigned)SH_EVT_SESSION_CLOSED);
        printf("meta_max:%u\n", (unsigned)SH_MAX_STREAM_META_BYTES);
        printf("feat_mask:%u\n", (unsigned)SH_FEAT_KNOWN_MASK);
        printf("gestalt:%08x:%08x:%08x\n",
               (unsigned)SH_GESTALT_PROTO_VAL,
               (unsigned)SH_GESTALT_CAPS_VAL,
               (unsigned)SH_GESTALT_CHECK_VAL);
        for (unsigned c = 1u; c <= 19u; c++) {
            if (strcmp(SheepHybridErrorName((uint16_t)c), "ERR_UNKNOWN") == 0) {
                return 2;
            }
        }
        return 0;
    }
    if (argc >= 3 && strcmp(argv[1], "validate_wire") == 0) {
        size_t len = 0;
        uint8_t *raw = read_all(argv[2], &len);
        SheepHybridFrameHeader hdr;
        SheepHybridFrameStatus st = SheepHybridValidateFrame(raw, len, 1u, &hdr);
        free(raw);
        if (st == SH_FRAME_VALID) puts("valid");
        else if (st == SH_FRAME_UNSUPPORTED_VERSION) puts("unsupported_version");
        else puts("malformed");
        return 0;
    }
    if (argc >= 3 && strcmp(argv[1], "validate_manifest") == 0) {
        size_t len = 0;
        uint8_t *raw = read_all(argv[2], &len);
        SheepHybridManifest m;
        int rc = SheepHybridParseManifest(raw, len, &m);
        free(raw);
        printf("%d\n", rc);
        return 0;
    }
    return 3;
}
"""
        with tempfile.TemporaryDirectory(prefix="ss-v10-sh-") as tmp:
            tmp_path = Path(tmp)
            src = tmp_path / "check_v10.c"
            exe = tmp_path / "check_v10"
            src.write_text(harness, encoding="utf-8")
            subprocess.run(
                [
                    "cc", "-std=c11", "-Wall", "-Wextra", "-Werror",
                    "-DSH_ENABLE_HOST_VALIDATION",
                    f"-I{ROOT / 'kit' / 'SheepHybrid'}",
                    str(ROOT / "kit" / "SheepHybrid" / "SheepHybrid.c"),
                    str(src),
                    "-o", str(exe),
                ],
                check=True,
            )

            out = subprocess.run([str(exe), "encode"], check=True, capture_output=True, text=True).stdout
            encoded: dict[str, bytes] = {}
            meta: dict[str, str] = {}
            for line in out.strip().splitlines():
                parts = line.split(":")
                if parts[0] in ("err_max", "evt_max", "meta_max", "feat_mask", "gestalt"):
                    meta[parts[0]] = ":".join(parts[1:])
                else:
                    n = int(parts[1])
                    raw = bytes.fromhex(parts[2])
                    self.assertEqual(len(raw), n)
                    encoded[parts[0]] = raw

            self.assertEqual(meta["err_max"], "19")
            self.assertEqual(meta["evt_max"], "7")
            self.assertEqual(meta["meta_max"], str(MAX_STREAM_META_BYTES))
            self.assertEqual(meta["feat_mask"], str(FEAT_KNOWN_MASK))
            self.assertEqual(meta["gestalt"], "53480100:4859000f:4879496d")

            for key in (
                "hello",
                "open_begin",
                "open_chunk",
                "open_commit",
                "submit",
                "poll",
                "stream_begin",
                "stream_begin_download",
                "stream_chunk",
                "stream_chunk_download_credit",
                "stream_commit",
                "stream_commit_download",
                "viewport_open",
                "tile_ack",
                "cancel",
                "close",
                "render_tile",
            ):
                with self.subTest(encode_op=key):
                    expected = (FIXTURES_DIR / "wire" / f"{key}_valid.bin").read_bytes()
                    self.assertEqual(encoded[key], expected)

            for fx in wire_fixtures:
                fx_path = FIXTURES_DIR / fx["path"]
                with self.subTest(validate_wire=fx["path"]):
                    got = subprocess.run(
                        [str(exe), "validate_wire", str(fx_path)],
                        check=True, capture_output=True, text=True,
                    ).stdout.strip()
                    self.assertEqual(got, fx["classification"])

            for name, expect_ok in (
                ("manifest_valid.bin", True),
                ("manifest_valid_streams.bin", True),
                ("manifest_bad_header_len.bin", False),
                ("manifest_bad_magic.bin", False),
                ("manifest_bad_package_id.bin", False),
                ("manifest_truncated.bin", False),
                ("manifest_unknown_opt_feature.bin", False),
                ("manifest_unsupported_version.bin", False),
                ("manifest_v04_rejected.bin", False),
            ):
                fx_path = FIXTURES_DIR / "package" / name
                with self.subTest(validate_manifest=name):
                    rc = int(subprocess.run(
                        [str(exe), "validate_manifest", str(fx_path)],
                        check=True, capture_output=True, text=True,
                    ).stdout.strip())
                    self.assertEqual(rc == 0, expect_ok, f"{name}: rc={rc}")


class ModuleFixtureV10Tests(unittest.TestCase):
    def test_all_15_module_fixtures(self) -> None:
        _, manifest = _load_pin_and_manifest()
        mod_fixtures = [f for f in manifest["fixtures"] if f["category"] == "module"]
        self.assertEqual(len(mod_fixtures), 15)

        for fx in mod_fixtures:
            p = FIXTURES_DIR / fx["path"]
            with self.subTest(module=fx["path"]):
                got = _validate_wasm_full(p.read_bytes())
                self.assertEqual(got, fx["classification"])

        for feat, name in (
            (0, "valid_feat0_core.wasm"),
            (1, "valid_feat1_tiles.wasm"),
            (2, "valid_feat2_streams.wasm"),
            (3, "valid_feat3_tiles_streams.wasm"),
        ):
            exps = validate_wasm_exports_for_features((FIXTURES_DIR / "module" / name).read_bytes(), feat)
            self.assertEqual(len(exps), 6 + (1 if feat & 1 else 0) + (2 if feat & 2 else 0))

        for bad_name in (
            "invalid_wrong_stream_commit_sig.wasm",
            "invalid_wrong_stream_export_sig.wasm",
        ):
            with self.subTest(bad_sig=bad_name):
                with self.assertRaisesRegex(ValueError, "signature mismatch"):
                    validate_wasm_exports_for_features(
                        (FIXTURES_DIR / "module" / bad_name).read_bytes(), 2
                    )


if __name__ == "__main__":
    unittest.main()
