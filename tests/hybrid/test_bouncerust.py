"""Compile, pack, verify, and optionally execute the #![no_std] BounceRust starter."""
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

from examples.BounceRust.build_wasm import build_bounce_wasm, has_wasm32_rustc
from tests.hybrid.sim_host import (
    DEFAULT_JSC_PATH,
    ERR_NO_DATA,
    ERR_STALE_SESSION,
    EVT_OPEN_READY,
    FEAT_SURFACE,
    GuestMemory,
    OP_GET_LAST_ERROR,
    OP_HELLO,
    OP_OPEN_BEGIN,
    OP_OPEN_CHUNK,
    OP_OPEN_COMMIT,
    OP_POLL,
    OP_SURFACE_ACQUIRE,
    OP_SURFACE_OPEN,
    OP_SURFACE_RENDER,
    PROTO_MAJOR_V10,
    PROTO_MINOR_V11,
    REPLY_OK_TAG,
    SimulatedHybridHost,
    encode_frame,
)
from tools.hybrid import CFRG_RES_ID, CFRG_RES_TYPE, MANIFEST_RES_ID, MANIFEST_RES_TYPE
from tools.hybrid.pack import pack_hybrid_macbinary
from tools.hybrid.rsrc import (
    ResourceEntry,
    build_macbinary,
    build_resource_fork,
    get_resource,
    parse_macbinary,
    parse_resource_fork,
)
from tools.hybrid.verify import verify_macbinary


def _make_synthetic_app_bin(name: str = "BounceRust") -> bytes:
    pef = b"Joy!peffpwpc" + bytes((i * 19) & 0xFF for i in range(1017))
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


@unittest.skipUnless(has_wasm32_rustc(), "rustc lacks wasm32-unknown-unknown target")
class BounceRustTests(unittest.TestCase):
    def test_compile_pack_verify_and_simhost_surface(self) -> None:
        with tempfile.TemporaryDirectory(prefix="bouncerust-") as tmp:
            wasm_path = Path(tmp) / "bounce.wasm"
            build_bounce_wasm(wasm_path)
            wasm = wasm_path.read_bytes()
            self.assertGreater(len(wasm), 100)
            self.assertTrue(wasm.startswith(b"\x00asm\x01\x00\x00\x00"))
            print(f"\nbounce.wasm compiled size: {len(wasm)} bytes")

            packed, info = pack_hybrid_macbinary(
                _make_synthetic_app_bin(),
                wasm,
                package_id="dev.sheepstation.bouncerust",
                app_version="1.1.0",
                format_major=1,
                format_minor=1,
                module_abi_major=1,
                module_abi_minor=1,
                required_features=FEAT_SURFACE,
                requested_mem_mib=4,
            )
            ver = verify_macbinary(packed, extract_payload=True)
            self.assertEqual(ver["format_version"], "1.1")
            self.assertEqual(ver["required_features"], FEAT_SURFACE)
            self.assertEqual(ver["wasm_max_pages"], 64)
            self.assertEqual(ver["payload"], wasm)

            if not DEFAULT_JSC_PATH.is_file():
                return

            mb = parse_macbinary(packed, strict_length=True)
            _, entries = parse_resource_fork(mb.rsrc_fork)
            man_entry = get_resource(entries, MANIFEST_RES_TYPE, MANIFEST_RES_ID)
            assert man_entry is not None
            pef = mb.data_fork[: ver["pef_length"]]

            host = SimulatedHybridHost(proto_major=PROTO_MAJOR_V10, proto_minor=PROTO_MINOR_V11)
            mem = GuestMemory(size=512 * 1024, base=0x00100000)
            try:
                host.set_approval(info["canonical_package_digest"], "approved")
                rep = host.handle(
                    encode_frame(OP_HELLO, proto_major=1, proto_minor=1, request_id=1),
                    mem,
                )
                self.assertEqual(rep[0] & 0xFFFF8000, REPLY_OK_TAG)
                epoch = rep[2]

                mem.write(0x00100000, man_entry.data)
                rep = host.handle(
                    encode_frame(
                        OP_OPEN_BEGIN,
                        proto_major=1,
                        proto_minor=1,
                        boot_epoch=epoch,
                        request_id=2,
                        payload=struct.pack(">IIII", 0x00100000, len(man_entry.data), len(pef), len(wasm)),
                    ),
                    mem,
                )
                self.assertEqual(rep[0] & 0xFFFF8000, REPLY_OK_TAG)
                sid, sgen = rep[1], rep[2]

                mem.write(0x00101000, pef)
                rep = host.handle(
                    encode_frame(
                        OP_OPEN_CHUNK,
                        flags=0,
                        proto_major=1,
                        proto_minor=1,
                        boot_epoch=epoch,
                        session_id=sid,
                        session_gen=sgen,
                        request_id=3,
                        payload=struct.pack(">III", 0, 0x00101000, len(pef)),
                    ),
                    mem,
                )
                self.assertEqual(rep[0] & 0xFFFF8000, REPLY_OK_TAG)

                mem.write(0x00102000, wasm)
                rep = host.handle(
                    encode_frame(
                        OP_OPEN_CHUNK,
                        flags=1,
                        proto_major=1,
                        proto_minor=1,
                        boot_epoch=epoch,
                        session_id=sid,
                        session_gen=sgen,
                        request_id=4,
                        payload=struct.pack(">III", 0, 0x00102000, len(wasm)),
                    ),
                    mem,
                )
                self.assertEqual(rep[0] & 0xFFFF8000, REPLY_OK_TAG)

                rep = host.handle(
                    encode_frame(
                        OP_OPEN_COMMIT,
                        proto_major=1,
                        proto_minor=1,
                        boot_epoch=epoch,
                        session_id=sid,
                        session_gen=sgen,
                        request_id=5,
                    ),
                    mem,
                )
                self.assertEqual(rep[0] & 0xFFFF8000, REPLY_OK_TAG)

                rep = host.handle(
                    encode_frame(
                        OP_POLL,
                        proto_major=1,
                        proto_minor=1,
                        boot_epoch=epoch,
                        session_id=sid,
                        session_gen=sgen,
                        request_id=6,
                        payload=struct.pack(">II", 0x00103000, 64),
                    ),
                    mem,
                )
                self.assertEqual(rep[0], REPLY_OK_TAG | EVT_OPEN_READY)
                self.assertEqual(rep[2], 0x00010001)

                # Open 64x48 surface (fast in JSC subprocess), render two frames, acquire strided.
                w, h = 64, 48
                rowbytes = 256 + 16
                rep = host.handle(
                    encode_frame(
                        OP_SURFACE_OPEN,
                        proto_major=1,
                        proto_minor=1,
                        boot_epoch=epoch,
                        session_id=sid,
                        session_gen=sgen,
                        request_id=7,
                        payload=struct.pack(">II", w, h),
                    ),
                    mem,
                )
                self.assertEqual(rep[0] & 0xFFFF8000, REPLY_OK_TAG)
                surf_gen = rep[1]

                # Render frame 1 at ts_ms = 0
                rep = host.handle(
                    encode_frame(
                        OP_SURFACE_RENDER,
                        proto_major=1,
                        proto_minor=1,
                        boot_epoch=epoch,
                        session_id=sid,
                        session_gen=sgen,
                        viewport_gen=surf_gen,
                        request_id=8,
                        doc_handle=1,
                        payload=struct.pack(">iii", 0, 0, 0),
                    ),
                    mem,
                )
                self.assertEqual(rep[0] & 0xFFFF8000, REPLY_OK_TAG)
                self.assertEqual(rep[1], 8)
                self.assertEqual(rep[2], surf_gen)
                self.assertEqual(rep[3], 0)
                dst_addr = 0x00110000
                packed_wh = (w << 16) | h
                rep = host.handle(
                    encode_frame(
                        OP_SURFACE_ACQUIRE,
                        proto_major=1,
                        proto_minor=1,
                        boot_epoch=epoch,
                        session_id=sid,
                        session_gen=sgen,
                        viewport_gen=surf_gen,
                        request_id=9,
                        payload=struct.pack(">IIII", dst_addr, rowbytes, packed_wh, 0),
                    ),
                    mem,
                )
                self.assertEqual(rep[0] & 0xFFFF8000, REPLY_OK_TAG)
                self.assertEqual(rep[3], 1)
                seq1 = rep[1]
                frame1 = mem.read(dst_addr, rowbytes * h)
                assert frame1 is not None

                # Same last_seq returns updated=0.
                rep = host.handle(
                    encode_frame(
                        OP_SURFACE_ACQUIRE,
                        proto_major=1,
                        proto_minor=1,
                        boot_epoch=epoch,
                        session_id=sid,
                        session_gen=sgen,
                        viewport_gen=surf_gen,
                        request_id=10,
                        payload=struct.pack(">IIII", dst_addr, rowbytes, packed_wh, seq1),
                    ),
                    mem,
                )
                self.assertEqual(rep[0] & 0xFFFF8000, REPLY_OK_TAG)
                self.assertEqual(rep[3], 0)

                # Render frame 2 at ts_ms = 250 with click anchor -> pixels must animate.
                rep = host.handle(
                    encode_frame(
                        OP_SURFACE_RENDER,
                        proto_major=1,
                        proto_minor=1,
                        boot_epoch=epoch,
                        session_id=sid,
                        session_gen=sgen,
                        viewport_gen=surf_gen,
                        request_id=11,
                        doc_handle=1,
                        payload=struct.pack(">iii", 42, 20, 250),
                    ),
                    mem,
                )
                self.assertEqual(rep[0] & 0xFFFF8000, REPLY_OK_TAG)
                self.assertEqual(rep[1], 11)
                self.assertEqual(rep[2], surf_gen)
                self.assertEqual(rep[3], 0)
                rep = host.handle(
                    encode_frame(
                        OP_SURFACE_ACQUIRE,
                        proto_major=1,
                        proto_minor=1,
                        boot_epoch=epoch,
                        session_id=sid,
                        session_gen=sgen,
                        viewport_gen=surf_gen,
                        request_id=12,
                        payload=struct.pack(">IIII", dst_addr, rowbytes, packed_wh, seq1),
                    ),
                    mem,
                )
                self.assertEqual(rep[0] & 0xFFFF8000, REPLY_OK_TAG)
                self.assertEqual(rep[3], 1)
                frame2 = mem.read(dst_addr, rowbytes * h)
                assert frame2 is not None
                self.assertNotEqual(hashlib.sha256(frame1).digest(), hashlib.sha256(frame2).digest())

                # Trigger stale surface_gen error and confirm GET_LAST_ERROR returns it.
                rep = host.handle(
                    encode_frame(
                        OP_SURFACE_RENDER,
                        proto_major=1,
                        proto_minor=1,
                        boot_epoch=epoch,
                        session_id=sid,
                        session_gen=sgen,
                        viewport_gen=surf_gen + 99,
                        request_id=13,
                        doc_handle=1,
                        payload=struct.pack(">iii", 0, 0, 300),
                    ),
                    mem,
                )
                self.assertNotEqual(rep[0] & 0xFFFF8000, REPLY_OK_TAG)
                rep = host.handle(
                    encode_frame(
                        OP_GET_LAST_ERROR,
                        proto_major=1,
                        proto_minor=1,
                        boot_epoch=epoch,
                        session_id=sid,
                        session_gen=sgen,
                        request_id=14,
                        payload=struct.pack(">II", 0x00104000, 256),
                    ),
                    mem,
                )
                self.assertEqual(rep[0] & 0xFFFF8000, REPLY_OK_TAG)
                self.assertEqual(rep[2], ERR_STALE_SESSION)
                self.assertEqual(rep[3], 0)
                msg = mem.read(0x00104000, rep[1])
                assert msg is not None and len(msg) == rep[1] and len(msg) > 0
                self.assertNotEqual(rep[1], rep[2])
                self.assertIn(b"Stale", msg)
                self.assertNotEqual(rep[0], REPLY_OK_TAG | ERR_NO_DATA)

                # Anti-swap check: bytes_written (12) != last_err_code (7).
                host._set_diag(host._sessions[sid], 7, "Twelve bytes")
                rep = host.handle(
                    encode_frame(
                        OP_GET_LAST_ERROR,
                        proto_major=1,
                        proto_minor=1,
                        boot_epoch=epoch,
                        session_id=sid,
                        session_gen=sgen,
                        request_id=15,
                        payload=struct.pack(">II", 0x00104000, 256),
                    ),
                    mem,
                )
                self.assertEqual(rep[0] & 0xFFFF8000, REPLY_OK_TAG)
                self.assertEqual(rep[1], 12)
                self.assertEqual(rep[2], 7)
                self.assertEqual(rep[3], 0)
                self.assertEqual(mem.read(0x00104000, 12), b"Twelve bytes")
            finally:
                host.close()


if __name__ == "__main__":
    unittest.main(verbosity=2)
