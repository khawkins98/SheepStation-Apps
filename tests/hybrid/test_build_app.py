"""Pure-Python unit tests for tools/hybrid/build_app.py (Hybrid 1.0/1.1)."""
from __future__ import annotations

import contextlib
import io
from pathlib import Path
import shutil
import struct
import sys
import tempfile
import unittest
from unittest import mock

ROOT = Path(__file__).resolve().parents[2]
if str(ROOT) not in sys.path:
    sys.path.insert(0, str(ROOT))

from tools.hybrid import (
    CFRG_RES_ID,
    CFRG_RES_TYPE,
    FEAT_STREAMS,
    FEAT_SURFACE,
    FEAT_V11_KNOWN_MASK,
    FEAT_VIEWPORT_TILES,
    MANIFEST_RES_ID,
    MANIFEST_RES_TYPE,
)
from tools.hybrid import build_app
from tools.hybrid.manifest import decode_manifest
from tools.hybrid.pack import _encode_uleb128, _wasm_section, _wasm_vec
from tools.hybrid.rsrc import (
    ResourceEntry,
    build_macbinary,
    build_resource_fork,
    get_resource,
    parse_macbinary,
    parse_resource_fork,
)
from tools.hybrid.sign import generate_keypair, verify_macbinary_signature
from tools.hybrid.verify import verify_hfs_disc, verify_macbinary
from tools.hybrid.wasm_fixtures import ABI_VERSION_V10, build_fixture_wasm


WASM_HEADER = b"\x00asm\x01\x00\x00\x00"
ABI_VERSION_V11 = 0x00010001


def _sleb128_i32(value: int) -> bytes:
    out = bytearray()
    while True:
        byte = value & 0x7F
        value >>= 7
        if (value == 0 and (byte & 0x40) == 0) or (value == -1 and (byte & 0x40) != 0):
            out.append(byte)
            break
        out.append(byte | 0x80)
    return bytes(out)


def _make_wasm_module(features: int = 0, *, abi_version: int = ABI_VERSION_V10) -> bytes:
    """Build a minimal valid zero-import Wasm module for the given feature mask."""
    types = [
        b"\x60\x00\x01\x7f",              # 0: () -> i32
        b"\x60\x01\x7f\x01\x7f",          # 1: (i32) -> i32
        b"\x60\x02\x7f\x7f\x00",          # 2: (i32, i32) -> ()
        b"\x60\x06" + b"\x7f" * 6 + b"\x01\x7f",  # 3: (i32 * 6) -> i32
    ]
    func_type_indices = [b"\x00", b"\x01", b"\x02", b"\x03", b"\x01"]

    def _exp(name: str, kind: int, idx: int) -> bytes:
        nb = name.encode("ascii")
        return _encode_uleb128(len(nb)) + nb + bytes([kind]) + _encode_uleb128(idx)

    def _body(code: bytes) -> bytes:
        raw = b"\x00" + code + b"\x0b"
        return _encode_uleb128(len(raw)) + raw

    exports = [
        _exp("memory", 0x02, 0),
        _exp("sh_abi_version", 0x00, 0),
        _exp("sh_alloc", 0x00, 1),
        _exp("sh_free", 0x00, 2),
        _exp("sh_dispatch", 0x00, 3),
        _exp("sh_close", 0x00, 4),
    ]
    bodies = [
        _body(b"\x41" + _sleb128_i32(abi_version)),
        _body(b"\x41\x00"),
        _body(b""),
        _body(b"\x41\x00"),
        _body(b"\x41\x00"),
    ]

    if features & FEAT_VIEWPORT_TILES:
        tidx = len(types)
        types.append(b"\x60\x07" + b"\x7f" * 7 + b"\x01\x7f")
        fidx = len(func_type_indices)
        func_type_indices.append(_encode_uleb128(tidx))
        exports.append(_exp("sh_render_tile", 0x00, fidx))
        bodies.append(_body(b"\x41\x00"))
    if features & FEAT_STREAMS:
        tidx_c = len(types)
        types.append(b"\x60\x08" + b"\x7f" * 8 + b"\x01\x7f")
        fidx_c = len(func_type_indices)
        func_type_indices.append(_encode_uleb128(tidx_c))
        exports.append(_exp("sh_stream_commit", 0x00, fidx_c))
        bodies.append(_body(b"\x41\x00"))

        tidx_e = len(types)
        types.append(b"\x60\x05" + b"\x7f" * 5 + b"\x01\x7f")
        fidx_e = len(func_type_indices)
        func_type_indices.append(_encode_uleb128(tidx_e))
        exports.append(_exp("sh_stream_export", 0x00, fidx_e))
        bodies.append(_body(b"\x41\x00"))
    if features & FEAT_SURFACE:
        fidx = len(func_type_indices)
        func_type_indices.append(b"\x03")  # reuse (i32 * 6) -> i32
        exports.append(_exp("sh_render_surface", 0x00, fidx))
        bodies.append(_body(b"\x41\x00"))

    return (
        WASM_HEADER
        + _wasm_section(1, _wasm_vec(types))
        + _wasm_section(3, _wasm_vec(func_type_indices))
        + _wasm_section(5, _wasm_vec([b"\x01\x01\x10"]))
        + _wasm_section(7, _wasm_vec(exports))
        + _wasm_section(10, _wasm_vec(bodies))
    )


def _make_synthetic_app_bin(name: str = "BounceRust") -> bytes:
    pef = b"Joy!peffpwpc" + bytes((i * 29) & 0xFF for i in range(1017))
    name_b = name.encode("mac_roman")
    raw_len = 42 + 1 + len(name_b)
    member_size = (raw_len + 3) & ~3
    cfrg = (
        struct.pack(">IIIIIIII", 0, 0, 1, 0, 0, 0, 0, 1)
        + struct.pack(
            ">4sIIIIhBBIIIHHH",
            b"pwpc", 0, 0, 0, 0, 0, 1, 1, 0, 0, 0, 0, 0, member_size,
        )
        + bytes([len(name_b)])
        + name_b
        + b"\x00" * (member_size - raw_len)
    )
    rsrc = build_resource_fork([
        ResourceEntry(CFRG_RES_TYPE, CFRG_RES_ID, 0, None, cfrg),
        ResourceEntry(b"SIZE", -1, 0, None, struct.pack(">HII", 0x4000, 16 << 20, 16 << 20)),
    ])
    return build_macbinary(
        None,
        name=name,
        ftype=b"APPL",
        fcreator=b"BnRs",
        data_fork=pef,
        rsrc_fork=rsrc,
    )


def _read_manifest(blob: bytes, *, expected_minor: int | None = None):
    mb = parse_macbinary(blob, strict_length=True)
    _, entries = parse_resource_fork(mb.rsrc_fork)
    entry = get_resource(entries, MANIFEST_RES_TYPE, MANIFEST_RES_ID)
    assert entry is not None
    return decode_manifest(entry.data, expected_major=1, expected_minor=expected_minor)


def _run_main(argv: list[str]) -> str:
    buf = io.StringIO()
    with contextlib.redirect_stdout(buf):
        rc = build_app.main(argv)
    if rc != 0:
        raise AssertionError(f"Expected exit code 0, got {rc}")
    return buf.getvalue()


class BuildAppTests(unittest.TestCase):
    def test_default_v10_pack_and_verify(self) -> None:
        with tempfile.TemporaryDirectory(prefix="build-app-v10-") as tmp:
            tdir = Path(tmp)
            build_dir = tdir / "build"
            build_dir.mkdir()
            (build_dir / "BounceRust.bin").write_bytes(_make_synthetic_app_bin("BounceRust"))
            wasm_path = tdir / "echo.wasm"
            wasm_path.write_bytes(build_fixture_wasm("echo_64k", abi_version=ABI_VERSION_V10))
            out_bin = tdir / "custom-out" / "App.bin"

            stdout = _run_main([
                "BounceRust",
                "--wasm", str(wasm_path),
                "--build-dir", str(build_dir),
                "--output", str(out_bin),
                "--skip-docker",
            ])
            self.assertIn("format=1.0", stdout)
            self.assertTrue(out_bin.is_file())
            blob = out_bin.read_bytes()
            ver = verify_macbinary(blob, expected_major=1, expected_minor=0)
            self.assertEqual(ver["format_version"], "1.0")
            self.assertEqual(ver["required_features"], 0)
            self.assertEqual(ver["optional_features"], 0)
            manifest = _read_manifest(blob, expected_minor=0)
            self.assertEqual((manifest.module_abi_major, manifest.module_abi_minor), (1, 0))

    def test_hex_required_features_auto_promotes_to_v11(self) -> None:
        with tempfile.TemporaryDirectory(prefix="build-app-v11-auto-") as tmp:
            tdir = Path(tmp)
            build_dir = tdir / "build"
            build_dir.mkdir()
            (build_dir / "BounceRust.bin").write_bytes(_make_synthetic_app_bin("BounceRust"))
            wasm_path = tdir / "surface.wasm"
            wasm_path.write_bytes(_make_wasm_module(FEAT_SURFACE, abi_version=ABI_VERSION_V11))
            out_bin = tdir / "out" / "BounceRust.bin"

            stdout = _run_main([
                "BounceRust",
                "--wasm", str(wasm_path),
                "--required-features", "0x4",
                "--build-dir", str(build_dir),
                "--output", str(out_bin),
                "--skip-docker",
            ])
            self.assertIn("format=1.1", stdout)
            blob = out_bin.read_bytes()
            ver = verify_macbinary(blob, expected_major=1, expected_minor=1)
            self.assertEqual(ver["format_version"], "1.1")
            self.assertEqual(ver["required_features"], FEAT_SURFACE)
            manifest = _read_manifest(blob, expected_minor=1)
            self.assertEqual((manifest.module_abi_major, manifest.module_abi_minor), (1, 1))

    def test_explicit_v11_and_optional_features_0x0007(self) -> None:
        with tempfile.TemporaryDirectory(prefix="build-app-v11-opt-") as tmp:
            tdir = Path(tmp)
            build_dir = tdir / "build"
            build_dir.mkdir()
            (build_dir / "BounceRust.bin").write_bytes(_make_synthetic_app_bin("BounceRust"))
            wasm_path = tdir / "all.wasm"
            wasm_path.write_bytes(_make_wasm_module(FEAT_V11_KNOWN_MASK, abi_version=ABI_VERSION_V11))
            out_bin = tdir / "custom.bin"

            _run_main([
                "BounceRust",
                "--wasm", str(wasm_path),
                "--format-minor", "1",
                "--module-abi-minor", "1",
                "--optional-features", "0x0007",
                "--build-dir", str(build_dir),
                "--output", str(out_bin),
                "--skip-docker",
            ])
            blob = out_bin.read_bytes()
            ver = verify_macbinary(blob, expected_major=1, expected_minor=1)
            self.assertEqual(ver["format_version"], "1.1")
            self.assertEqual(ver["optional_features"], FEAT_VIEWPORT_TILES | FEAT_STREAMS | FEAT_SURFACE)
            manifest = _read_manifest(blob, expected_minor=1)
            self.assertEqual((manifest.module_abi_major, manifest.module_abi_minor), (1, 1))

    @unittest.skipUnless(
        all(shutil.which(cmd) for cmd in ("hformat", "hcopy", "humount")),
        "hfsutils not installed",
    )
    def test_hfs_image_and_volume_label(self) -> None:
        with tempfile.TemporaryDirectory(prefix="build-app-hfs-") as tmp:
            tdir = Path(tmp)
            build_dir = tdir / "build"
            build_dir.mkdir()
            (build_dir / "BounceRust.bin").write_bytes(_make_synthetic_app_bin("BounceRust"))
            wasm_path = tdir / "surface.wasm"
            wasm_path.write_bytes(_make_wasm_module(FEAT_SURFACE, abi_version=ABI_VERSION_V11))
            out_bin = tdir / "BounceRust.bin"
            hfs_img = tdir / "BounceRust.img"

            stdout = _run_main([
                "BounceRust",
                "--wasm", str(wasm_path),
                "--required-features", "0x4",
                "--build-dir", str(build_dir),
                "--output", str(out_bin),
                "--hfs-image", str(hfs_img),
                "--volume-label", "BounceTest",
                "--skip-docker",
            ])
            self.assertIn("Wrapped", stdout)
            self.assertTrue(hfs_img.is_file())
            ver = verify_hfs_disc(
                hfs_img.read_bytes(),
                app_name="BounceRust",
                expected_major=1,
                expected_minor=1,
            )
            self.assertEqual(ver["format_version"], "1.1")
            self.assertEqual(ver["required_features"], FEAT_SURFACE)

    def test_rejects_invalid_flags_and_paths(self) -> None:
        with tempfile.TemporaryDirectory(prefix="build-app-neg-") as tmp:
            tdir = Path(tmp)
            build_dir = tdir / "build"
            build_dir.mkdir()
            (build_dir / "BounceRust.bin").write_bytes(_make_synthetic_app_bin("BounceRust"))
            wasm_path = tdir / "surface.wasm"
            wasm_path.write_bytes(_make_wasm_module(FEAT_SURFACE, abi_version=ABI_VERSION_V11))

            for bad_flag, bad_val in (
                ("--required-features", "-1"),
                ("--required-features", "0x10000"),
                ("--optional-features", "-1"),
                ("--optional-features", "0x10000"),
            ):
                with self.assertRaises(SystemExit) as ctx:
                    with contextlib.redirect_stderr(io.StringIO()):
                        build_app.main([
                            "BounceRust",
                            "--wasm", str(wasm_path),
                            bad_flag, bad_val,
                            "--build-dir", str(build_dir),
                            "--output", str(tdir / "out.bin"),
                            "--skip-docker",
                        ])
                self.assertNotEqual(ctx.exception.code, 0)

            for extra in (
                ["--format-minor", "0", "--required-features", "4"],
                ["--format-minor", "0", "--optional-features", "0x4"],
                ["--format-minor", "0", "--module-abi-minor", "1"],
            ):
                with self.assertRaises(SystemExit) as ctx:
                    with contextlib.redirect_stderr(io.StringIO()):
                        build_app.main([
                            "BounceRust",
                            "--wasm", str(wasm_path),
                            *extra,
                            "--build-dir", str(build_dir),
                            "--output", str(tdir / "out.bin"),
                            "--skip-docker",
                        ])
                self.assertNotEqual(ctx.exception.code, 0)

            with self.assertRaisesRegex(ValueError, "Invalid app name"):
                build_app.main([
                    "../evil",
                    "--wasm", str(wasm_path),
                    "--build-dir", str(build_dir),
                    "--output", str(tdir / "out.bin"),
                    "--skip-docker",
                ])

            with self.assertRaisesRegex(ValueError, "must reside under"):
                build_app.main([
                    "BounceRust",
                    "--wasm", str(wasm_path),
                    "--build-dir", str(build_dir),
                    "--output", str(tdir / "out.bin"),
                ])

    def test_validate_docker_build_dir_boundaries(self) -> None:
        with tempfile.TemporaryDirectory(prefix="build-app-bnd-") as tmp:
            tdir = Path(tmp)
            fake_root = tdir / "repo"
            outside = tdir / "outside"
            fake_root.mkdir()
            outside.mkdir()
            (fake_root / "build").mkdir()
            link = fake_root / "build" / "escape"
            link.symlink_to(outside)

            with mock.patch.object(build_app, "ROOT", fake_root):
                with self.assertRaisesRegex(ValueError, "must reside under"):
                    build_app._validate_docker_build_dir(link)
                with self.assertRaisesRegex(ValueError, "not the repository root"):
                    build_app._validate_docker_build_dir(fake_root)
                for protected in (".git", "apps", "examples", "kit", "tools", "tests", "docs"):
                    with self.assertRaisesRegex(ValueError, "must not mount over source directory"):
                        build_app._validate_docker_build_dir(fake_root / protected / "sub")
                resolved, rel = build_app._validate_docker_build_dir(fake_root / "build" / "ok")
                self.assertEqual(resolved, (fake_root / "build" / "ok").resolve())
                self.assertEqual(rel, "build/ok")
                resolved_out, rel_out = build_app._validate_docker_build_dir(fake_root / "out" / "ok")
                self.assertEqual(resolved_out, (fake_root / "out" / "ok").resolve())
                self.assertEqual(rel_out, "out/ok")

            colon_root = tdir / "repo:colon"
            colon_root.mkdir()
            with mock.patch.object(build_app, "ROOT", colon_root):
                with self.assertRaisesRegex(ValueError, "must not contain ':'"):
                    build_app._validate_docker_build_dir(colon_root / "build" / "app")

    def test_build_retro68_uses_positional_shell_args(self) -> None:
        with tempfile.TemporaryDirectory(prefix="build-app-cmd-") as tmp:
            tdir = Path(tmp)
            fake_root = tdir / "repo"
            app_dir = fake_root / "examples" / "BounceRust"
            app_dir.mkdir(parents=True)
            (fake_root / "tools").mkdir()
            (fake_root / "tools" / "retro68.lock").write_text("retro68:test\n", encoding="utf-8")
            build_dir = fake_root / "build" / "dir with;semi"
            build_dir.mkdir(parents=True)
            (build_dir / "BounceRust.bin").write_bytes(_make_synthetic_app_bin("BounceRust"))

            with mock.patch.object(build_app, "ROOT", fake_root):
                with mock.patch.object(build_app.subprocess, "run") as mock_run:
                    out = build_app._build_retro68(app_dir, build_dir, "BounceRust_APPL", "BounceRust")

            self.assertEqual(out, (build_dir / "BounceRust.bin").resolve())
            mock_run.assert_called_once()
            cmd = mock_run.call_args.args[0]
            sh_idx = cmd.index("sh")
            self.assertEqual(cmd[sh_idx : sh_idx + 2], ["sh", "-ec"])
            script = cmd[sh_idx + 2]
            self.assertNotIn("dir with;semi", script)
            self.assertIn('"$1"', script)
            self.assertIn('"$2"', script)
            self.assertIn('"$3"', script)
            self.assertEqual(
                cmd[sh_idx + 3 :],
                ["_", "/src/examples/BounceRust", "/src/build/dir with;semi", "BounceRust_APPL"],
            )

    def test_auto_promotion_and_v10_optional_features(self) -> None:
        with tempfile.TemporaryDirectory(prefix="build-app-promo-") as tmp:
            tdir = Path(tmp)
            build_dir = tdir / "build"
            build_dir.mkdir()
            (build_dir / "BounceRust.bin").write_bytes(_make_synthetic_app_bin("BounceRust"))

            for feat, wasm_name in (
                (FEAT_VIEWPORT_TILES, "tiles.wasm"),
                (FEAT_STREAMS, "streams.wasm"),
            ):
                wasm_path = tdir / wasm_name
                wasm_path.write_bytes(_make_wasm_module(feat, abi_version=ABI_VERSION_V10))
                out_bin = tdir / f"out-{feat}.bin"
                _run_main([
                    "BounceRust",
                    "--wasm", str(wasm_path),
                    "--optional-features", hex(feat),
                    "--build-dir", str(build_dir),
                    "--output", str(out_bin),
                    "--skip-docker",
                ])
                ver = verify_macbinary(out_bin.read_bytes(), expected_major=1, expected_minor=0)
                self.assertEqual(ver["format_version"], "1.0")
                self.assertEqual(ver["optional_features"], feat)

            surf_wasm = tdir / "surf.wasm"
            surf_wasm.write_bytes(_make_wasm_module(FEAT_SURFACE, abi_version=ABI_VERSION_V11))
            out_opt_surf = tdir / "out-opt-surf.bin"
            _run_main([
                "BounceRust",
                "--wasm", str(surf_wasm),
                "--optional-features", "0x4",
                "--build-dir", str(build_dir),
                "--output", str(out_opt_surf),
                "--skip-docker",
            ])
            ver = verify_macbinary(out_opt_surf.read_bytes(), expected_major=1, expected_minor=1)
            self.assertEqual(ver["format_version"], "1.1")
            self.assertEqual(ver["optional_features"], FEAT_SURFACE)
            self.assertEqual(ver["required_features"], 0)
            man = _read_manifest(out_opt_surf.read_bytes(), expected_minor=1)
            self.assertEqual((man.module_abi_major, man.module_abi_minor), (1, 1))

            abi11_wasm = tdir / "abi11.wasm"
            abi11_wasm.write_bytes(_make_wasm_module(0, abi_version=ABI_VERSION_V11))
            out_abi11 = tdir / "out-abi11.bin"
            _run_main([
                "BounceRust",
                "--wasm", str(abi11_wasm),
                "--module-abi-minor", "1",
                "--build-dir", str(build_dir),
                "--output", str(out_abi11),
                "--skip-docker",
            ])
            ver = verify_macbinary(out_abi11.read_bytes(), expected_major=1, expected_minor=1)
            self.assertEqual(ver["format_version"], "1.1")
            man = _read_manifest(out_abi11.read_bytes(), expected_minor=1)
            self.assertEqual((man.module_abi_major, man.module_abi_minor), (1, 1))

    @unittest.skipUnless(shutil.which("openssl") is not None, "openssl not installed")
    def test_signed_v11_roundtrip(self) -> None:
        with tempfile.TemporaryDirectory(prefix="build-app-sign-v11-") as tmp:
            tdir = Path(tmp)
            build_dir = tdir / "build"
            build_dir.mkdir()
            (build_dir / "BounceRust.bin").write_bytes(_make_synthetic_app_bin("BounceRust"))
            wasm_path = tdir / "surface.wasm"
            wasm_path.write_bytes(_make_wasm_module(FEAT_SURFACE, abi_version=ABI_VERSION_V11))
            key_path = tdir / "pub.pem"
            gen = generate_keypair(key_path, publisher_id="org.example.BouncePub")
            out_bin = tdir / "BounceRust-signed.bin"
            argv = [
                "BounceRust",
                "--wasm", str(wasm_path),
                "--required-features", "0x4",
                "--build-dir", str(build_dir),
                "--output", str(out_bin),
                "--sign-key", str(key_path),
                "--publisher-id", "org.example.BouncePub",
                "--skip-docker",
            ]
            has_hfs = all(shutil.which(cmd) for cmd in ("hformat", "hcopy", "humount"))
            hfs_img = tdir / "BounceRust-signed.img"
            if has_hfs:
                argv.extend(["--hfs-image", str(hfs_img), "--volume-label", "SignedV11"])

            stdout = _run_main(argv)
            self.assertIn("format=1.1", stdout)
            self.assertIn("signed=org.example.BouncePub", stdout)
            blob = out_bin.read_bytes()
            ver = verify_macbinary(blob, expected_major=1, expected_minor=1, require_signed=True)
            self.assertEqual(ver["format_version"], "1.1")
            self.assertTrue(ver["signed"])
            self.assertEqual(ver["publisher_id"], "org.example.BouncePub")
            self.assertEqual(ver["pubkey_sha256"], gen["pubkey_sha256"])

            sig_ver = verify_macbinary_signature(blob)
            self.assertTrue(sig_ver["valid"])
            self.assertEqual(sig_ver["publisher_id"], "org.example.BouncePub")
            self.assertEqual(sig_ver["canonical_package_digest"], ver["canonical_package_digest"])

            if has_hfs:
                hfs_ver = verify_hfs_disc(
                    hfs_img.read_bytes(),
                    app_name="BounceRust",
                    expected_major=1,
                    expected_minor=1,
                    require_signed=True,
                )
                self.assertEqual(hfs_ver["format_version"], "1.1")
                self.assertTrue(hfs_ver["signed"])
                self.assertEqual(hfs_ver["publisher_id"], "org.example.BouncePub")


if __name__ == "__main__":
    unittest.main(verbosity=2)
