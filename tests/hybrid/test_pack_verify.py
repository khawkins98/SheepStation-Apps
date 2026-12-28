"""Offline unit tests for tools/hybrid/ packager, verifier, cfrg, manifest, and HFS sizing."""
from __future__ import annotations

import hashlib
from pathlib import Path
import struct
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]
if str(ROOT) not in sys.path:
    sys.path.insert(0, str(ROOT))

from tools.hybrid import CFRG_RES_ID, CFRG_RES_TYPE, MANIFEST_RES_ID, MANIFEST_RES_TYPE, STAGE0_LADDER
from tools.hybrid.cfrg import parse_cfrg, patch_cfrg_length, verify_cfrg
from tools.hybrid.hfs_image import build_hfs_disc, compute_hfs_volume_size
from tools.hybrid.manifest import (
    HybridManifest,
    canonical_package_digest,
    decode_manifest,
    encode_manifest,
)
from tools.hybrid.pack import generate_ladder_payload, pack_hybrid_macbinary
from tools.hybrid.rsrc import (
    ResourceEntry,
    build_macbinary,
    build_resource_fork,
    get_resource,
    parse_macbinary,
    parse_resource_fork,
    set_resource,
)
from tools.hybrid.verify import verify_hfs_disc, verify_macbinary


def _make_synthetic_cfrg(name: bytes = b"TestApp", code_length: int = 0) -> bytes:
    header = struct.pack(">IIIIIIII", 0, 0, 1, 0, 0, 0, 0, 1)
    pstr = bytes([len(name)]) + name
    # Align member size to 4 bytes per Multiverse.r `align long;`.
    raw_len = 42 + len(pstr)
    member_size = (raw_len + 3) & ~3
    pad = b"\x00" * (member_size - raw_len)
    member = struct.pack(
        ">4sIIIIhBBIIIHHH",
        b"pwpc",
        0,       # updateLevel
        0,       # currentVersion
        0,       # oldDefVersion
        0,       # appStackSize
        0,       # appSubFolderID
        1,       # kApplicationCFrag
        1,       # kDataForkCFragLocator
        0,       # offset
        code_length,
        0,       # spaceID
        0,       # forkKind
        0,       # extensionCount
        member_size,
    ) + pstr + pad
    return header + member


def _make_synthetic_app_bin(pef_size: int = 1029, name: str = "TestApp") -> bytes:
    pef = b"Joy!peffpwpc" + bytes((i * 37) & 0xFF for i in range(pef_size - 12))
    cfrg = _make_synthetic_cfrg(name.encode("mac_roman"), code_length=0)
    entries = [
        ResourceEntry(res_type=CFRG_RES_TYPE, res_id=CFRG_RES_ID, attrs=0, name=None, data=cfrg),
        ResourceEntry(res_type=b"SIZE", res_id=-1, attrs=0, name=None, data=struct.pack(">HII", 0x4000, 16 << 20, 16 << 20)),
        ResourceEntry(res_type=b"ICN#", res_id=128, attrs=0x20, name=b"appicon", data=b"\xAA" * 256),
        ResourceEntry(res_type=b"FREF", res_id=128, attrs=0, name=b"applref", data=b"APPL\x00\x00\x00"),
    ]
    rsrc = build_resource_fork(entries)
    return build_macbinary(
        None,
        name=name,
        ftype=b"APPL",
        fcreator=b"ShHp",
        flags_hi=0x00,
        flags_lo=0x00,
        data_fork=pef,
        rsrc_fork=rsrc,
    )


class ResourceAndMacBinaryTests(unittest.TestCase):
    def test_two_types_same_id_roundtrip(self) -> None:
        entries = [
            ResourceEntry(b"ICN#", 128, 0x20, b"icon", b"\x11" * 32),
            ResourceEntry(b"FREF", 128, 0x00, b"fref", b"APPL\x00\x00"),
            ResourceEntry(b"ShHM", 128, 0x00, None, b"\x22" * 220),
            ResourceEntry(b"SIZE", -1, 0x00, None, b"\x00" * 10),
        ]
        raw = build_resource_fork(entries, map_attrs=0x0080)
        map_attrs, parsed = parse_resource_fork(raw)
        self.assertEqual(map_attrs, 0x0080)
        self.assertEqual(len(parsed), 4)
        self.assertEqual(get_resource(parsed, b"ICN#", 128).data, b"\x11" * 32)
        self.assertEqual(get_resource(parsed, b"ICN#", 128).name, b"icon")
        self.assertEqual(get_resource(parsed, b"FREF", 128).data, b"APPL\x00\x00")
        self.assertEqual(get_resource(parsed, b"ShHM", 128).data, b"\x22" * 220)
        self.assertIsNone(get_resource(parsed, b"ShHM", 129))

        # Replacing one type must leave the other types sharing ID 128 untouched.
        replaced = set_resource(parsed, b"ShHM", 128, b"\x33" * 220)
        _, reparsed = parse_resource_fork(build_resource_fork(replaced))
        self.assertEqual(get_resource(reparsed, b"ICN#", 128).data, b"\x11" * 32)
        self.assertEqual(get_resource(reparsed, b"FREF", 128).data, b"APPL\x00\x00")
        self.assertEqual(get_resource(reparsed, b"ShHM", 128).data, b"\x33" * 220)

    def test_duplicate_type_id_rejected(self) -> None:
        dup = [
            ResourceEntry(b"STR ", 128, 0, None, b"a"),
            ResourceEntry(b"STR ", 128, 0, None, b"b"),
        ]
        with self.assertRaisesRegex(ValueError, "Duplicate resource"):
            build_resource_fork(dup)

    def test_rsrc_truncation_guards(self) -> None:
        entries = [ResourceEntry(b"STR ", 128, 0, b"hello", b"\x05hello")]
        raw = build_resource_fork(entries)
        for cut in (0, 8, 15, 200, len(raw) - 1):
            with self.assertRaises(ValueError):
                parse_resource_fork(raw[:cut])

    def test_macbinary_crc_and_truncation(self) -> None:
        blob = _make_synthetic_app_bin()
        mb = parse_macbinary(blob)
        self.assertEqual(mb.ftype, b"APPL")
        self.assertEqual(mb.fcreator, b"ShHp")

        # Flip one byte in header -> CRC mismatch.
        corrupt = bytearray(blob)
        corrupt[73] ^= 0x01
        with self.assertRaisesRegex(ValueError, "CRC-16"):
            parse_macbinary(bytes(corrupt))

        # Truncate tail padding -> rejected under strict_length=True.
        with self.assertRaises(ValueError):
            parse_macbinary(blob[:-1], strict_length=True)

        # Trailing garbage byte -> rejected.
        with self.assertRaisesRegex(ValueError, "trailing bytes"):
            parse_macbinary(blob + b"\x00", strict_length=True)


class CfrgAndManifestTests(unittest.TestCase):
    def test_cfrg_rejects_kwholefork_zero(self) -> None:
        cfrg = _make_synthetic_cfrg(code_length=0)
        with self.assertRaisesRegex(ValueError, "kWholeFork"):
            verify_cfrg(cfrg, 1029)
        patched = patch_cfrg_length(cfrg, 1029)
        member = verify_cfrg(patched, 1029)
        self.assertEqual(member.length, 1029)
        with self.assertRaisesRegex(ValueError, "mismatch"):
            verify_cfrg(patched, 1030)
        _, members = parse_cfrg(patched)
        self.assertEqual(members[0].name, b"TestApp")
        # Trailing garbage byte rejected.
        with self.assertRaisesRegex(ValueError, "trailing bytes"):
            parse_cfrg(patched + b"\x00")

    def test_manifest_roundtrip_and_invalid_fields(self) -> None:
        pef_h = hashlib.sha256(b"pef").digest()
        pay_h = hashlib.sha256(b"pay").digest()
        m = HybridManifest(
            pef_length=1029,
            payload_offset=1032,
            payload_length=65536,
            pef_sha256=pef_h,
            payload_sha256=pay_h,
            package_id="dev.sheepstation.probe-0.1",
            app_version="0.1.0",
            optional_features=1,
        )
        raw = encode_manifest(m)
        self.assertEqual(len(raw), 220)
        decoded = decode_manifest(raw)
        self.assertEqual(decoded, m)

        # Canonical digest matches spec: SHA-256(manifest[0..212] || pef_sha256 || payload_sha256).
        expected = hashlib.sha256(raw[:212] + pef_h + pay_h).hexdigest()
        self.assertEqual(canonical_package_digest(raw), expected)

        # Bad magic.
        bad = bytearray(raw)
        bad[0:4] = b"NOPE"
        with self.assertRaisesRegex(ValueError, "magic"):
            decode_manifest(bytes(bad))

        # Bad version (2.0 unsupported; 1.0 is frozen current).
        bad = bytearray(raw)
        struct.pack_into(">HH", bad, 4, 2, 0)
        with self.assertRaisesRegex(ValueError, "version"):
            decode_manifest(bytes(bad))
        # Legacy 0.1 rejected in 1.0 decoder.
        bad = bytearray(raw)
        struct.pack_into(">HH", bad, 4, 0, 1)
        with self.assertRaisesRegex(ValueError, "version"):
            decode_manifest(bytes(bad))

        # Bad payload alignment.
        bad = bytearray(raw)
        struct.pack_into(">I", bad, 36, 1030)
        with self.assertRaisesRegex(ValueError, "payload_offset"):
            decode_manifest(bytes(bad))

        # Bad package_id (uppercase not permitted).
        with self.assertRaisesRegex(ValueError, "package_id"):
            encode_manifest(HybridManifest(
                pef_length=1029, payload_offset=1032, payload_length=64,
                pef_sha256=pef_h, payload_sha256=pay_h,
                package_id="Bad.ID", app_version="0.1.0",
            ))

        # Nonzero trailing byte after NUL in package_id.
        bad = bytearray(raw)
        bad[179] = ord("x")
        with self.assertRaisesRegex(ValueError, "Non-zero padding"):
            decode_manifest(bytes(bad))

        # Nonzero sig_offset with zero sig_length rejected.
        bad = bytearray(raw)
        struct.pack_into(">I", bad, 212, 16)
        with self.assertRaisesRegex(ValueError, "sig_offset"):
            decode_manifest(bytes(bad))

        # Nonzero required_features rejected in 0.1.
        bad = bytearray(raw)
        struct.pack_into(">H", bad, 12, 1)
        with self.assertRaisesRegex(ValueError, "required_features"):
            decode_manifest(bytes(bad))

        # Zero requested_mem_mib and requested_timeout_ms rejected.
        bad = bytearray(raw)
        struct.pack_into(">I", bad, 44, 0)
        with self.assertRaisesRegex(ValueError, "requested_mem_mib"):
            decode_manifest(bytes(bad))
        bad = bytearray(raw)
        struct.pack_into(">I", bad, 48, 0)
        with self.assertRaisesRegex(ValueError, "requested_timeout_ms"):
            decode_manifest(bytes(bad))

        # Signed 32-bit fork cap (0x7FFFFFFF) enforced.
        bad = bytearray(raw)
        struct.pack_into(">I", bad, 40, 0x80000000)
        with self.assertRaisesRegex(ValueError, "payload_length|signed 32-bit"):
            decode_manifest(bytes(bad))
        bad = bytearray(raw)
        struct.pack_into(">I", bad, 40, 0x7FFFFF00)
        with self.assertRaisesRegex(ValueError, "signed 32-bit"):
            decode_manifest(bytes(bad))


class PackVerifyAndHfsTests(unittest.TestCase):
    def test_pack_verify_and_tamper_detection(self) -> None:
        base_bin = _make_synthetic_app_bin(pef_size=1029)
        payload = generate_ladder_payload(65536, seed=7)
        self.assertTrue(payload.startswith(b"\x00asm\x01\x00\x00\x00"))
        packed, info = pack_hybrid_macbinary(
            base_bin, payload, package_id="dev.sheepstation.unit", app_version="0.1.0"
        )
        self.assertEqual(info["pad_length"], 3)  # 1029 -> 1032
        ver = verify_macbinary(packed, extract_payload=True)
        self.assertEqual(ver["payload"], payload)
        self.assertEqual(ver["canonical_package_digest"], info["canonical_package_digest"])

        # Finder-flag and filename invariance of canonical package digest.
        mb = parse_macbinary(packed)
        renamed = build_macbinary(
            mb.header,
            name="Renamed Probe Copy",
            flags_hi=mb.flags_hi | 0x20,
            flags_lo=0x01,
            data_fork=mb.data_fork,
            rsrc_fork=mb.rsrc_fork,
        )
        ver_renamed = verify_macbinary(renamed)
        self.assertEqual(ver_renamed["canonical_package_digest"], ver["canonical_package_digest"])

        # Tamper 1 byte in PEF -> rejected.
        tamper_pef = bytearray(mb.data_fork)
        tamper_pef[20] ^= 0xFF
        bad_bin = build_macbinary(mb.header, data_fork=bytes(tamper_pef), rsrc_fork=mb.rsrc_fork)
        with self.assertRaisesRegex(ValueError, "PEF SHA-256"):
            verify_macbinary(bad_bin)

        # Tamper 1 pad byte -> rejected.
        tamper_pad = bytearray(mb.data_fork)
        tamper_pad[1030] = 0x01
        bad_bin = build_macbinary(mb.header, data_fork=bytes(tamper_pad), rsrc_fork=mb.rsrc_fork)
        with self.assertRaisesRegex(ValueError, "padding"):
            verify_macbinary(bad_bin)

        # Tamper 1 byte in payload -> rejected.
        tamper_pay = bytearray(mb.data_fork)
        tamper_pay[-1] ^= 0x01
        bad_bin = build_macbinary(mb.header, data_fork=bytes(tamper_pay), rsrc_fork=mb.rsrc_fork)
        with self.assertRaisesRegex(ValueError, "Payload SHA-256"):
            verify_macbinary(bad_bin)

        # Tamper 'cfrg' 0 back to kWholeFork == 0 -> rejected.
        _, entries = parse_resource_fork(mb.rsrc_fork)
        cfrg = get_resource(entries, CFRG_RES_TYPE, CFRG_RES_ID)
        bad_cfrg = bytearray(cfrg.data)
        struct.pack_into(">I", bad_cfrg, 32 + 28, 0)
        bad_rsrc = build_resource_fork(set_resource(entries, CFRG_RES_TYPE, CFRG_RES_ID, bytes(bad_cfrg)))
        bad_bin = build_macbinary(mb.header, data_fork=mb.data_fork, rsrc_fork=bad_rsrc)
        with self.assertRaisesRegex(ValueError, "kWholeFork"):
            verify_macbinary(bad_bin)

    def test_dynamic_hfs_sizing_and_full_ladder_roundtrip(self) -> None:
        base_bin = _make_synthetic_app_bin(pef_size=12345, name="Probe")
        with tempfile.TemporaryDirectory() as tmp:
            tmp_path = Path(tmp)
            for idx, (label, size) in enumerate(STAGE0_LADDER):
                vol_bytes = compute_hfs_volume_size(12352 + size, 4096)
                self.assertEqual(vol_bytes % 2048, 0)
                self.assertGreaterEqual(vol_bytes, max(4 * 1024 * 1024, 12352 + size))

                payload = generate_ladder_payload(size, seed=100 + idx)
                app_name = f"Probe {label}"
                packed, pack_info = pack_hybrid_macbinary(
                    base_bin, payload, package_id=f"dev.sheepstation.test.{label}", name=app_name
                )
                dsk_path = tmp_path / f"probe-{label}.dsk"
                build_hfs_disc(packed, dsk_path, app_name=app_name, volume_label=f"Test {label}")
                ver = verify_hfs_disc(dsk_path.read_bytes(), app_name=app_name, extract_payload=True)
                self.assertEqual(ver["payload_sha256"], pack_info["payload_sha256"])
                self.assertEqual(ver["canonical_package_digest"], pack_info["canonical_package_digest"])
                self.assertEqual(ver["payload"], payload)

        # Reject '/' in app_name and > 2 GiB HFS volume size.
        with self.assertRaisesRegex(ValueError, "Invalid classic Mac app name"):
            build_hfs_disc(base_bin, Path("/tmp/unused-hybrid.dsk"), app_name="Bad/Name", volume_label="Test")
        with self.assertRaisesRegex(ValueError, "2 GiB"):
            compute_hfs_volume_size(2 * 1024 * 1024 * 1024, 1024)

    def _pack_raw_for_verify_test(
        self,
        base_bin: bytes,
        wasm: bytes,
        *,
        format_minor: int = 0,
        module_abi_minor: int = 0,
        required_features: int = 0,
        optional_features: int = 0,
    ) -> bytes:
        mb = parse_macbinary(base_bin, strict_length=False)
        pef = mb.data_fork
        pay_off = (len(pef) + 7) & ~7
        data_fork = pef + b"\x00" * (pay_off - len(pef)) + wasm
        manifest_bytes = encode_manifest(
            HybridManifest(
                pef_length=len(pef),
                payload_offset=pay_off,
                payload_length=len(wasm),
                pef_sha256=hashlib.sha256(pef).digest(),
                payload_sha256=hashlib.sha256(wasm).digest(),
                package_id="dev.sheepstation.badwasm",
                app_version="1.0.0",
                format_minor=format_minor,
                min_sdk_minor=format_minor,
                min_runtime_minor=format_minor,
                module_abi_minor=module_abi_minor,
                required_features=required_features,
                optional_features=optional_features,
            ),
            expected_minor=format_minor,
        )
        _, entries = parse_resource_fork(mb.rsrc_fork)
        cfrg = get_resource(entries, CFRG_RES_TYPE, CFRG_RES_ID)
        entries = set_resource(entries, CFRG_RES_TYPE, CFRG_RES_ID, patch_cfrg_length(cfrg.data, len(pef)))
        entries = set_resource(entries, MANIFEST_RES_TYPE, MANIFEST_RES_ID, manifest_bytes)
        return build_macbinary(mb.header, name=mb.name, data_fork=data_fork, rsrc_fork=build_resource_fork(entries))

    def test_wasm_exports_and_imports_rejected_at_pack_and_verify(self) -> None:
        def _uleb(val: int) -> bytes:
            out = bytearray()
            while True:
                b = val & 0x7F
                val >>= 7
                if val:
                    b |= 0x80
                out.append(b)
                if not val:
                    return bytes(out)

        def _sec(sid: int, body: bytes) -> bytes:
            return bytes([sid]) + _uleb(len(body)) + body

        def _vec(items: list[bytes]) -> bytes:
            return _uleb(len(items)) + b"".join(items)

        def _exp(name: str, kind: int, idx: int) -> bytes:
            nb = name.encode("ascii")
            return _uleb(len(nb)) + nb + bytes([kind]) + _uleb(idx)

        def _make_wasm(*, include_import: bool = False, drop_close: bool = False, add_extra: bool = False) -> bytes:
            type_sec = _sec(1, _vec([
                b"\x60\x00\x01\x7f",
                b"\x60\x01\x7f\x01\x7f",
                b"\x60\x02\x7f\x7f\x00",
                b"\x60\x06" + b"\x7f" * 6 + b"\x01\x7f",
            ]))
            imp_sec = _sec(2, _vec([b"\x01e\x01f\x00\x00"])) if include_import else b""
            fn_offset = 1 if include_import else 0
            funcs = [b"\x00", b"\x01", b"\x02", b"\x03", b"\x01"]
            if add_extra:
                funcs.append(b"\x00")
            func_sec = _sec(3, _vec(funcs))
            mem_sec = _sec(5, _vec([b"\x01\x01\x10"]))
            exps = [
                _exp("memory", 0x02, 0),
                _exp("sh_abi_version", 0x00, fn_offset + 0),
                _exp("sh_alloc", 0x00, fn_offset + 1),
                _exp("sh_free", 0x00, fn_offset + 2),
                _exp("sh_dispatch", 0x00, fn_offset + 3),
            ]
            if not drop_close:
                exps.append(_exp("sh_close", 0x00, fn_offset + 4))
            if add_extra:
                exps.append(_exp("sh_extra_bogus", 0x00, fn_offset + 5))
            exp_sec = _sec(7, _vec(exps))
            bodies = [
                b"\x06\x00\x41\x80\x80\x04\x0b",
                b"\x04\x00\x41\x00\x0b",
                b"\x02\x00\x0b",
                b"\x04\x00\x41\x00\x0b",
                b"\x04\x00\x41\x00\x0b",
            ]
            if add_extra:
                bodies.append(b"\x04\x00\x41\x00\x0b")
            code_sec = _sec(10, _vec(bodies))
            return b"\x00asm\x01\x00\x00\x00" + type_sec + imp_sec + func_sec + mem_sec + exp_sec + code_sec

        base_bin = _make_synthetic_app_bin(pef_size=1029)
        cases = (
            ("missing_export", _make_wasm(drop_close=True), 0, "export mismatch"),
            ("extra_export", _make_wasm(add_extra=True), 0, "export mismatch"),
            ("has_import", _make_wasm(include_import=True), 0, "zero imports"),
            ("feature_mismatch", _make_wasm(), 1, "export mismatch"),
        )
        for label, bad_wasm, opt_feat, pattern in cases:
            with self.subTest(case=label):
                with self.assertRaisesRegex(ValueError, pattern):
                    pack_hybrid_macbinary(
                        base_bin,
                        bad_wasm,
                        package_id="dev.sheepstation.badwasm",
                        optional_features=opt_feat,
                    )
                tampered_bin = self._pack_raw_for_verify_test(
                    base_bin, bad_wasm, optional_features=opt_feat
                )
                with self.assertRaisesRegex(ValueError, pattern):
                    verify_macbinary(tampered_bin)

    def test_v11_surface_and_benign_linker_exports(self) -> None:
        def _uleb(val: int) -> bytes:
            out = bytearray()
            while True:
                b = val & 0x7F
                val >>= 7
                if val:
                    b |= 0x80
                out.append(b)
                if not val:
                    return bytes(out)

        def _sec(sid: int, body: bytes) -> bytes:
            return bytes([sid]) + _uleb(len(body)) + body

        def _vec(items: list[bytes]) -> bytes:
            return _uleb(len(items)) + b"".join(items)

        def _exp(name: str, kind: int, idx: int) -> bytes:
            nb = name.encode("ascii")
            return _uleb(len(nb)) + nb + bytes([kind]) + _uleb(idx)

        def _make_v11_wasm(
            *,
            abi_bytes: bytes = b"\x81\x80\x04",
            abi_body_override: bytes | None = None,
            include_surface: bool = True,
            extra_exports: list[tuple[str, int, int]] = (),
        ) -> bytes:
            type_sec = _sec(1, _vec([
                b"\x60\x00\x01\x7f",
                b"\x60\x01\x7f\x01\x7f",
                b"\x60\x02\x7f\x7f\x00",
                b"\x60\x06" + b"\x7f" * 6 + b"\x01\x7f",
            ]))
            funcs = [b"\x00", b"\x01", b"\x02", b"\x03", b"\x01"]
            if include_surface:
                funcs.append(b"\x03")
            for name, kind, _ in extra_exports:
                if kind == 0x00:
                    funcs.append(b"\x00")
            func_sec = _sec(3, _vec(funcs))
            table_sec = _sec(4, _vec([b"\x70\x00\x01"]))
            mem_sec = _sec(5, _vec([b"\x01\x01\x10"]))
            global_sec = _sec(6, _vec([
                b"\x7f\x00\x41\x10\x0b",
                b"\x7f\x00\x41\x20\x0b",
            ]))
            exps = [
                _exp("memory", 0x02, 0),
                _exp("sh_abi_version", 0x00, 0),
                _exp("sh_alloc", 0x00, 1),
                _exp("sh_free", 0x00, 2),
                _exp("sh_dispatch", 0x00, 3),
                _exp("sh_close", 0x00, 4),
            ]
            if include_surface:
                exps.append(_exp("sh_render_surface", 0x00, 5))
            for name, kind, idx in extra_exports:
                exps.append(_exp(name, kind, idx))
            exp_sec = _sec(7, _vec(exps))
            bodies = [
                abi_body_override if abi_body_override is not None else (
                    bytes([1 + len(abi_bytes) + 2, 0x00, 0x41]) + abi_bytes + b"\x0b"
                ),
                b"\x04\x00\x41\x00\x0b",
                b"\x02\x00\x0b",
                b"\x04\x00\x41\x00\x0b",
                b"\x04\x00\x41\x00\x0b",
            ]
            if include_surface:
                bodies.append(b"\x04\x00\x41\x00\x0b")
            for _, kind, _ in extra_exports:
                if kind == 0x00:
                    bodies.append(b"\x04\x00\x41\x00\x0b")
            code_sec = _sec(10, _vec(bodies))
            return (
                b"\x00asm\x01\x00\x00\x00"
                + type_sec + func_sec + table_sec + mem_sec + global_sec + exp_sec + code_sec
            )

        base_bin = _make_synthetic_app_bin(pef_size=1029)

        # Benign linker exports accepted for 1.1 with required_features=4.
        good_wasm = _make_v11_wasm(
            extra_exports=[
                ("__data_end", 0x03, 0),
                ("__heap_base", 0x03, 1),
                ("__indirect_function_table", 0x01, 0),
            ]
        )
        packed, _ = pack_hybrid_macbinary(
            base_bin,
            good_wasm,
            package_id="dev.sheepstation.v11good",
            format_minor=1,
            module_abi_minor=1,
            required_features=4,
        )
        ver = verify_macbinary(packed)
        self.assertEqual(ver["format_version"], "1.1")
        self.assertEqual(ver["required_features"], 4)

        # Wrong-kind __data_end, unknown exported func/global/table, missing sh_render_surface,
        # unknown feature bit 0x08, and unsupported sh_abi_version() return rejected.
        bad_cases = (
            ("wrong_kind_data_end", _make_v11_wasm(extra_exports=[("__data_end", 0x00, 6)]), 4, "kind mismatch"),
            ("unknown_export_func", _make_v11_wasm(extra_exports=[("sneaky_fn", 0x00, 6)]), 4, "export mismatch"),
            ("unknown_export_global", _make_v11_wasm(extra_exports=[("__other_global", 0x03, 0)]), 4, "export mismatch"),
            ("unknown_export_table", _make_v11_wasm(extra_exports=[("my_table", 0x01, 0)]), 4, "export mismatch"),
            ("missing_surface_export", _make_v11_wasm(include_surface=False), 4, "export mismatch"),
            ("unknown_feature_bit_8", _make_v11_wasm(), 8, "Unknown required_features"),
            ("bad_abi_version", _make_v11_wasm(abi_bytes=b"\x80\x80\x08"), 4, "sh_abi_version"),
            ("non_canonical_abi_body", _make_v11_wasm(abi_body_override=b"\x07\x00\x01\x41\x81\x80\x04\x0b"), 4, "canonical i32.const"),
        )
        for label, bad_wasm, req_feat, pattern in bad_cases:
            with self.subTest(case=label):
                with self.assertRaisesRegex(ValueError, pattern):
                    pack_hybrid_macbinary(
                        base_bin,
                        bad_wasm,
                        package_id="dev.sheepstation.v11bad",
                        format_minor=1,
                        module_abi_minor=1,
                        required_features=req_feat,
                    )
                if req_feat != 8:
                    raw = self._pack_raw_for_verify_test(
                        base_bin,
                        bad_wasm,
                        format_minor=1,
                        module_abi_minor=1,
                        required_features=req_feat,
                    )
                    with self.assertRaisesRegex(ValueError, pattern):
                        verify_macbinary(raw)


if __name__ == "__main__":
    unittest.main(verbosity=2)
