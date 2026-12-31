"""Stage 4 (1.0) SheepPhoto wire & streaming protocol tests over sim_host.py."""
from __future__ import annotations

import hashlib
import json
from pathlib import Path
import struct
import sys
import unittest

ROOT = Path(__file__).resolve().parents[2]
if str(ROOT) not in sys.path:
    sys.path.insert(0, str(ROOT))

from tests.hybrid.sim_host import (
    EVT_JOB_REPLY,
    EVT_OPEN_READY,
    EVT_STREAM_CHUNK,
    EVT_STREAM_CREDIT,
    FEAT_STREAMS,
    FEAT_VIEWPORT_TILES,
    GuestMemory,
    MAX_CHUNK_BYTES,
    OP_HELLO,
    OP_OPEN_BEGIN,
    OP_OPEN_CHUNK,
    OP_OPEN_COMMIT,
    OP_POLL,
    OP_STREAM_BEGIN,
    OP_STREAM_CHUNK,
    OP_STREAM_COMMIT,
    PROTO_MAJOR_V10,
    PROTO_MINOR_V10,
    REPLY_OK_TAG,
    SimulatedHybridHost,
    encode_frame,
)
from tools.hybrid import FORMAT_MAJOR, FORMAT_MINOR, MODULE_ABI_MAJOR, MODULE_ABI_MINOR, SIZE_PARTITION_BYTES
from tools.hybrid.manifest import HybridManifest, canonical_package_digest, encode_manifest
from tools.hybrid.pack import pack_hybrid_macbinary
from tools.hybrid.rsrc import build_macbinary, build_resource_fork, set_resource
from tools.hybrid.verify import validate_wasm_exports_for_features, verify_macbinary
from tools.hybrid.wasm_fixtures import (
    ABI_VERSION_V10,
    FUNCTYPE,
    I32,
    WASM_MAGIC_VERSION,
    _func_body,
    _global_get,
    _global_set,
    _local_get,
    _local_set,
    _name,
    _s32,
    _section,
    _uleb128,
    _vec,
)

INSPECT_REPLY = (
    b'{"handle":1,"revision":0,"width":2048,"height":2048,'
    b'"layer_count":3,"has_icc":true,"icc_bytes":652,'
    b'"undo_depth":0,"redo_depth":0,"unsupported_features":[],"lossy_save_risks":[],"layers":['
    b'{"id":2,"name":"BackgroundCanvas","kind":"raster","visible":true,"opacity":1.0,"has_mask":false,"children":[]},'
    b'{"id":4,"name":"ForegroundGroup","kind":"group","visible":true,"opacity":1.0,"has_mask":false,"children":['
    b'{"id":3,"name":"TopDetail","kind":"raster","visible":true,"opacity":1.0,"has_mask":true,"children":[]}]}]}'
)


def _is_ok(rep: tuple[int, int, int, int]) -> bool:
    return (rep[0] & 0xFFFF8000) == REPLY_OK_TAG


def _evt_kind(rep: tuple[int, int, int, int]) -> int:
    return rep[0] & 0x7FFF


def _build_sheepphoto_stub_wasm(export_bytes: bytes) -> bytes:
    """Minimal zero-import 9-export ABI 1.0 stub mirroring SheepPhoto's stream contracts."""
    types = [
        bytes([FUNCTYPE]) + _vec([]) + _vec([bytes([I32])]),
        bytes([FUNCTYPE]) + _vec([bytes([I32])]) + _vec([bytes([I32])]),
        bytes([FUNCTYPE]) + _vec([bytes([I32]), bytes([I32])]) + _vec([]),
        bytes([FUNCTYPE]) + _vec([bytes([I32])] * 6) + _vec([bytes([I32])]),
        bytes([FUNCTYPE]) + _vec([bytes([I32])] * 7) + _vec([bytes([I32])]),
        bytes([FUNCTYPE]) + _vec([bytes([I32])] * 8) + _vec([bytes([I32])]),
        bytes([FUNCTYPE]) + _vec([bytes([I32])] * 5) + _vec([bytes([I32])]),
    ]
    funcs = [b"\x00", b"\x01", b"\x02", b"\x03", b"\x01", b"\x04", b"\x05", b"\x06"]
    exps = [
        _name("memory") + b"\x02" + _uleb128(0),
        _name("sh_abi_version") + b"\x00" + _uleb128(0),
        _name("sh_alloc") + b"\x00" + _uleb128(1),
        _name("sh_free") + b"\x00" + _uleb128(2),
        _name("sh_dispatch") + b"\x00" + _uleb128(3),
        _name("sh_close") + b"\x00" + _uleb128(4),
        _name("sh_render_tile") + b"\x00" + _uleb128(5),
        _name("sh_stream_commit") + b"\x00" + _uleb128(6),
        _name("sh_stream_export") + b"\x00" + _uleb128(7),
    ]
    # Data segment layout:
    #   offset 16: INSPECT_REPLY JSON
    #   offset 1024: export_bytes
    data_off_export = 1024
    heap_base = (data_off_export + len(export_bytes) + 15) & ~15
    data_sec = _section(
        11,
        _vec([
            b"\x00" + _s32(16) + b"\x0b" + _uleb128(len(INSPECT_REPLY)) + INSPECT_REPLY,
            b"\x00" + _s32(data_off_export) + b"\x0b" + _uleb128(len(export_bytes)) + export_bytes,
        ]),
    )
    # sh_stream_commit: requires handle==0 and kind==1, copies INSPECT_REPLY to resp_ptr.
    code_commit = b"".join([
        _local_get(0), _s32(0), b"\x47", b"\x04", bytes([I32]), _s32(-3), b"\x05",
        _local_get(1), _s32(1), b"\x47", b"\x04", bytes([I32]), _s32(-3), b"\x05",
        _local_get(7), _s32(len(INSPECT_REPLY)), b"\x49", b"\x04", bytes([I32]), _s32(-5), b"\x05",
        _s32(0), _local_set(8),
        b"\x02\x40\x03\x40",
        _local_get(8), _s32(len(INSPECT_REPLY)), b"\x4f\x0d\x01",
        _local_get(6), _local_get(8), b"\x6a",
        _s32(16), _local_get(8), b"\x6a", b"\x2d\x00\x00", b"\x3a\x00\x00",
        _local_get(8), _s32(1), b"\x6a", _local_set(8),
        b"\x0c\x00\x0b\x0b",
        _s32(len(INSPECT_REPLY)),
        b"\x0b\x0b\x0b",
    ])
    # sh_stream_export: requires handle==1 and kind==2, returns data_off_export.
    code_export = b"".join([
        _local_get(0), _s32(1), b"\x47", b"\x04", bytes([I32]), _s32(-1), b"\x05",
        _local_get(1), _s32(2), b"\x47", b"\x04", bytes([I32]), _s32(-3), b"\x05",
        _local_get(4), _s32(len(export_bytes)), b"\x36\x02\x00",
        _s32(data_off_export),
        b"\x0b\x0b",
    ])
    bodies = [
        _func_body([], _s32(ABI_VERSION_V10)),
        _func_body(
            [(1, I32)],
            _global_get(0) + _local_set(1) +
            _global_get(0) + _local_get(0) + _s32(7) + b"\x6a" + _s32(-8) + b"\x71" + b"\x6a" + _global_set(0) +
            _local_get(1),
        ),
        _func_body([], b""),
        _func_body([], _s32(0)),
        _func_body([], _s32(0)),
        _func_body([], _s32(0)),
        _func_body([(1, I32)], code_commit),
        _func_body([], code_export),
    ]
    mem_pages = max(4, (heap_base + 65536 + 65535) // 65536)
    return (
        WASM_MAGIC_VERSION
        + _section(1, _vec(types))
        + _section(3, _vec(funcs))
        + _section(5, _vec([b"\x01" + _uleb128(mem_pages) + _uleb128(mem_pages + 4)]))
        + _section(6, _vec([bytes([I32, 0x01]) + _s32(heap_base) + b"\x0b"]))
        + _section(7, _vec(exps))
        + _section(10, _vec(bodies))
        + data_sec
    )


class TestSheepPhotoWire(unittest.TestCase):
    def test_streamed_open_doc_handle_zero_and_chunked_save_copy(self) -> None:
        export_blob = bytes((i * 37 + 13) & 0xFF for i in range(90000))
        wasm = _build_sheepphoto_stub_wasm(export_blob)
        self.assertEqual(len(validate_wasm_exports_for_features(wasm, FEAT_VIEWPORT_TILES | FEAT_STREAMS)), 9)

        pef = b"Joy!peffpwpc" + b"\x00" * 68
        m = HybridManifest(
            format_major=FORMAT_MAJOR,
            format_minor=FORMAT_MINOR,
            optional_features=FEAT_VIEWPORT_TILES | FEAT_STREAMS,
            module_abi_major=MODULE_ABI_MAJOR,
            module_abi_minor=MODULE_ABI_MINOR,
            pef_offset=0,
            pef_length=len(pef),
            payload_offset=len(pef),
            payload_length=len(wasm),
            requested_mem_mib=256,
            requested_timeout_ms=30000,
            pef_sha256=hashlib.sha256(pef).digest(),
            payload_sha256=hashlib.sha256(wasm).digest(),
            package_id="dev.sheepstation.sheepphoto",
            app_version="1.0.0",
        )
        m_bytes = encode_manifest(m)
        digest = canonical_package_digest(m_bytes)

        host = SimulatedHybridHost(proto_major=PROTO_MAJOR_V10, proto_minor=PROTO_MINOR_V10)
        host.set_approval(digest, "approved", allow_tiles=True)
        mem = GuestMemory()
        b = mem.base
        try:
            rep = host.handle(encode_frame(OP_HELLO, proto_major=PROTO_MAJOR_V10, proto_minor=PROTO_MINOR_V10, request_id=1), mem)
            self.assertTrue(_is_ok(rep))
            epoch = rep[2]

            mem.write(b + 0x1000, m_bytes)
            rep = host.handle(
                encode_frame(
                    OP_OPEN_BEGIN, proto_major=PROTO_MAJOR_V10, proto_minor=PROTO_MINOR_V10, boot_epoch=epoch, request_id=2,
                    payload=struct.pack(">IIII", b + 0x1000, len(m_bytes), len(pef), len(wasm)),
                ),
                mem,
            )
            self.assertTrue(_is_ok(rep))
            sid, sgen = rep[1], rep[2]

            mem.write(b + 0x2000, pef)
            self.assertTrue(_is_ok(host.handle(
                encode_frame(
                    OP_OPEN_CHUNK, proto_major=PROTO_MAJOR_V10, proto_minor=PROTO_MINOR_V10, boot_epoch=epoch,
                    session_id=sid, session_gen=sgen, flags=0, request_id=3,
                    payload=struct.pack(">III", 0, b + 0x2000, len(pef)),
                ),
                mem,
            )))
            off = 0
            rid = 4
            while off < len(wasm):
                chunk = wasm[off : off + MAX_CHUNK_BYTES]
                mem.write(b + 0x4000, chunk)
                self.assertTrue(_is_ok(host.handle(
                    encode_frame(
                        OP_OPEN_CHUNK, proto_major=PROTO_MAJOR_V10, proto_minor=PROTO_MINOR_V10, boot_epoch=epoch,
                        session_id=sid, session_gen=sgen, flags=1, request_id=rid,
                        payload=struct.pack(">III", off, b + 0x4000, len(chunk)),
                    ),
                    mem,
                )))
                off += len(chunk)
                rid += 1

            self.assertTrue(_is_ok(host.handle(
                encode_frame(
                    OP_OPEN_COMMIT, proto_major=PROTO_MAJOR_V10, proto_minor=PROTO_MINOR_V10, boot_epoch=epoch,
                    session_id=sid, session_gen=sgen, request_id=rid,
                ),
                mem,
            )))
            rid += 1
            rep = host.handle(
                encode_frame(
                    OP_POLL, proto_major=PROTO_MAJOR_V10, proto_minor=PROTO_MINOR_V10, boot_epoch=epoch,
                    session_id=sid, session_gen=sgen, request_id=rid,
                    payload=struct.pack(">II", b + 0x10000, 4096),
                ),
                mem,
            )
            self.assertEqual(_evt_kind(rep), EVT_OPEN_READY)
            rid += 1

            # 1) Streamed Open Project (doc_handle MUST be 0, stream_kind = 1).
            open_blob = b"PK\x03\x04FAKE-PCRAFT-" * 3000
            rep = host.handle(
                encode_frame(
                    OP_STREAM_BEGIN, proto_major=PROTO_MAJOR_V10, proto_minor=PROTO_MINOR_V10, boot_epoch=epoch,
                    session_id=sid, session_gen=sgen, flags=0, doc_handle=0, request_id=rid,
                    payload=struct.pack(">IIII", 1, len(open_blob), 0, 0),
                ),
                mem,
            )
            self.assertTrue(_is_ok(rep))
            up_sid = rep[1]
            rid += 1
            off = 0
            seq = 0
            while off < len(open_blob):
                chunk = open_blob[off : off + MAX_CHUNK_BYTES]
                mem.write(b + 0x20000, chunk)
                self.assertTrue(_is_ok(host.handle(
                    encode_frame(
                        OP_STREAM_CHUNK, proto_major=PROTO_MAJOR_V10, proto_minor=PROTO_MINOR_V10, boot_epoch=epoch,
                        session_id=sid, session_gen=sgen, flags=0, request_id=rid,
                        payload=struct.pack(">IIII", up_sid, seq, b + 0x20000, len(chunk)),
                    ),
                    mem,
                )))
                off += len(chunk)
                seq += 1
                rid += 1

            mem.write(b + 0x30000, hashlib.sha256(open_blob).digest())
            self.assertTrue(_is_ok(host.handle(
                encode_frame(
                    OP_STREAM_COMMIT, proto_major=PROTO_MAJOR_V10, proto_minor=PROTO_MINOR_V10, boot_epoch=epoch,
                    session_id=sid, session_gen=sgen, flags=0, doc_handle=0, request_id=rid,
                    payload=struct.pack(">II", up_sid, b + 0x30000),
                ),
                mem,
            )))
            rid += 1
            rep = host.handle(
                encode_frame(
                    OP_POLL, proto_major=PROTO_MAJOR_V10, proto_minor=PROTO_MINOR_V10, boot_epoch=epoch,
                    session_id=sid, session_gen=sgen, request_id=rid,
                    payload=struct.pack(">II", b + 0x40000, 4096),
                ),
                mem,
            )
            self.assertEqual(_evt_kind(rep), EVT_JOB_REPLY)
            parsed = json.loads(mem.read(b + 0x40000, rep[3]).decode("utf-8"))
            self.assertEqual(parsed["handle"], 1)
            self.assertEqual(parsed["width"], 2048)
            self.assertEqual(parsed["icc_bytes"], 652)
            rid += 1

            # 2) Streamed Save Copy (doc_handle = 1, stream_kind = 2, <= 32 KiB chunks).
            rep = host.handle(
                encode_frame(
                    OP_STREAM_BEGIN, proto_major=PROTO_MAJOR_V10, proto_minor=PROTO_MINOR_V10, boot_epoch=epoch,
                    session_id=sid, session_gen=sgen, flags=1, doc_handle=1, request_id=rid,
                    payload=struct.pack(">IIII", 2, 0, 0, 0),
                ),
                mem,
            )
            self.assertTrue(_is_ok(rep))
            dn_sid = rep[1]
            rid += 1
            rep = host.handle(
                encode_frame(
                    OP_POLL, proto_major=PROTO_MAJOR_V10, proto_minor=PROTO_MINOR_V10, boot_epoch=epoch,
                    session_id=sid, session_gen=sgen, request_id=rid,
                    payload=struct.pack(">II", b + 0x40000, MAX_CHUNK_BYTES),
                ),
                mem,
            )
            self.assertEqual(_evt_kind(rep), EVT_STREAM_CREDIT)
            total_len = rep[2]
            self.assertEqual(total_len, len(export_blob))
            rid += 1

            collected = bytearray()
            while len(collected) < total_len:
                rep = host.handle(
                    encode_frame(
                        OP_POLL, proto_major=PROTO_MAJOR_V10, proto_minor=PROTO_MINOR_V10, boot_epoch=epoch,
                        session_id=sid, session_gen=sgen, request_id=rid,
                        payload=struct.pack(">II", b + 0x40000, MAX_CHUNK_BYTES),
                    ),
                    mem,
                )
                self.assertEqual(_evt_kind(rep), EVT_STREAM_CHUNK)
                collected.extend(mem.read(b + 0x40000, rep[3]))
                rid += 1
                if len(collected) < total_len:
                    self.assertTrue(_is_ok(host.handle(
                        encode_frame(
                            OP_STREAM_CHUNK, proto_major=PROTO_MAJOR_V10, proto_minor=PROTO_MINOR_V10, boot_epoch=epoch,
                            session_id=sid, session_gen=sgen, flags=1, request_id=rid,
                            payload=struct.pack(">IIII", dn_sid, 1, 0, 0),
                        ),
                        mem,
                    )))
                    rid += 1

            self.assertEqual(bytes(collected), export_blob)
            sha = hashlib.sha256(collected).digest()
            mem.write(b + 0x30000, sha)
            self.assertTrue(_is_ok(host.handle(
                encode_frame(
                    OP_STREAM_COMMIT, proto_major=PROTO_MAJOR_V10, proto_minor=PROTO_MINOR_V10, boot_epoch=epoch,
                    session_id=sid, session_gen=sgen, flags=1, doc_handle=1, request_id=rid,
                    payload=struct.pack(">II", dn_sid, b + 0x30000),
                ),
                mem,
            )))
            rid += 1
            rep = host.handle(
                encode_frame(
                    OP_POLL, proto_major=PROTO_MAJOR_V10, proto_minor=PROTO_MINOR_V10, boot_epoch=epoch,
                    session_id=sid, session_gen=sgen, request_id=rid,
                    payload=struct.pack(">II", b + 0x50000, 32),
                ),
                mem,
            )
            self.assertEqual(_evt_kind(rep), EVT_JOB_REPLY)
            self.assertEqual(mem.read(b + 0x50000, 32), sha)
        finally:
            host.close()

    def test_stage4_manifest_invariants_if_built(self) -> None:
        mpath = ROOT / "out/hybrid-stage4/manifest.json"
        if not mpath.is_file():
            self.skipTest("out/hybrid-stage4/manifest.json not built yet")
        m = json.loads(mpath.read_text(encoding="utf-8"))
        self.assertTrue(m["pef_equal_v1_v2"])
        v1 = m["apps"]["sheepphoto_v1"]
        v2 = m["apps"]["sheepphoto_v2"]
        self.assertEqual(v1["size_partition_bytes"], SIZE_PARTITION_BYTES)
        self.assertEqual(v1["optional_features"], 3)
        self.assertEqual(v1["requested_mem_mib"], 512)
        self.assertEqual(v2["requested_mem_mib"], 512)
        self.assertGreaterEqual(v1["requested_mem_mib"] * 16, 8192)
        self.assertGreaterEqual(v2["requested_mem_mib"] * 16, 8192)
        self.assertEqual(len(v1["exports"]), 9)
        self.assertEqual(len(v2["exports"]), 9)
        self.assertEqual(v1["pef_sha256"], v2["pef_sha256"])
        self.assertNotEqual(v1["payload_sha256"], v2["payload_sha256"])
        self.assertNotEqual(v1["canonical_package_digest"], v2["canonical_package_digest"])
        self.assertEqual(v1["engine_caps"]["engine_variant"], "v1")
        self.assertEqual(v2["engine_caps"]["engine_variant"], "v2")
        self.assertEqual(m["discs"]["Scratch2M"]["size"], 2 * 1024 * 1024)
        self.assertEqual(m["discs"]["SheepPhoto-Project"]["reference_file"]["type"], "PCrf")
        self.assertEqual(m["discs"]["SheepPhoto-Project"]["reference_file"]["creator"], "ShPh")


    def test_verify_rejects_requested_mem_smaller_than_wasm_max_pages(self) -> None:
        pef = b"Joy!peffpwpc" + b"\x00" * 68
        name = b"SheepPhoto"
        member_size = (42 + 1 + len(name) + 3) & ~3
        cfrg_hdr = struct.pack(">IIIIIIII", 0, 0, 1, 0, 0, 0, 0, 1)
        cfrg_mem = struct.pack(
            ">4sIIIIhBBIIIHHH",
            b"pwpc", 0, 0, 0, 0, 0, 1, 1, 0, 0, 0, 0, 0, member_size,
        ) + bytes([len(name)]) + name
        cfrg = cfrg_hdr + cfrg_mem.ljust(member_size, b"\x00")
        rsrc = build_resource_fork(set_resource([], b"cfrg", 0, cfrg))
        hdr = bytearray(128)
        hdr[65:69] = b"APPL"
        hdr[69:73] = b"ShPh"
        base_bin = build_macbinary(bytes(hdr), name="SheepPhoto", data_fork=pef, rsrc_fork=rsrc)
        # Minimal valid ABI 1.0 module with bounded memory(min=4, max=4096) (256 MiB).
        types = [
            bytes([FUNCTYPE]) + _vec([]) + _vec([bytes([I32])]),
            bytes([FUNCTYPE]) + _vec([bytes([I32])]) + _vec([bytes([I32])]),
            bytes([FUNCTYPE]) + _vec([bytes([I32]), bytes([I32])]) + _vec([]),
            bytes([FUNCTYPE]) + _vec([bytes([I32])] * 6) + _vec([bytes([I32])]),
        ]
        funcs = [b"\x00", b"\x01", b"\x02", b"\x03", b"\x01"]
        exps = [
            _name("memory") + b"\x02" + _uleb128(0),
            _name("sh_abi_version") + b"\x00" + _uleb128(0),
            _name("sh_alloc") + b"\x00" + _uleb128(1),
            _name("sh_free") + b"\x00" + _uleb128(2),
            _name("sh_dispatch") + b"\x00" + _uleb128(3),
            _name("sh_close") + b"\x00" + _uleb128(4),
        ]
        bodies = [
            _func_body([], _s32(ABI_VERSION_V10)),
            _func_body([], _s32(0)),
            _func_body([], b""),
            _func_body([], _s32(0)),
            _func_body([], _s32(0)),
        ]
        big_mem_wasm = (
            WASM_MAGIC_VERSION
            + _section(1, _vec(types))
            + _section(3, _vec(funcs))
            + _section(5, _vec([b"\x01" + _uleb128(4) + _uleb128(4096)]))
            + _section(7, _vec(exps))
            + _section(10, _vec(bodies))
        )
        with self.assertRaisesRegex(ValueError, "requested_mem_mib=16.*max_pages=4096"):
            pack_hybrid_macbinary(
                base_bin, big_mem_wasm,
                package_id="dev.sheepstation.sheepphoto",
                requested_mem_mib=16,
            )
        good_bin, _ = pack_hybrid_macbinary(
            base_bin, big_mem_wasm,
            package_id="dev.sheepstation.sheepphoto",
            requested_mem_mib=256,
        )
        ver = verify_macbinary(good_bin)
        self.assertEqual(ver["requested_mem_mib"], 256)
        self.assertEqual(ver["wasm_max_pages"], 4096)


if __name__ == "__main__":
    unittest.main()
