"""Conformance tests for SheepStation Hybrid Applications 1.0 simulated host & SHSG v1."""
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

from tests.hybrid.sim_host import (
    DEFAULT_JSC_PATH,
    ERR_BAD_VERSION,
    ERR_BUSY,
    ERR_DISABLED,
    ERR_MALFORMED,
    ERR_REVOKED,
    ERR_UNAPPROVED,
    EVT_JOB_REPLY,
    EVT_OPEN_READY,
    EVT_STREAM_CHUNK,
    EVT_STREAM_CREDIT,
    FEAT_KNOWN_MASK,
    FEAT_STREAMS,
    FEAT_VIEWPORT_TILES,
    GESTALT_CAPS_SEL,
    GESTALT_CAPS_VAL,
    GESTALT_KEY_SEL,
    GESTALT_KEY_VAL_V10,
    GESTALT_MAGIC_SEL,
    GESTALT_MAGIC_VAL_V10,
    GuestMemory,
    MAX_CHUNK_BYTES,
    MAX_STREAM_META_BYTES,
    MODULE_ABI_V10,
    OP_CANCEL,
    OP_CLOSE,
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
    REPLY_ERR_TAG,
    REPLY_OK_TAG,
    STREAM_MAX_CREDITS,
    SimulatedHybridHost,
    encode_frame,
)
from tools.hybrid.manifest import HybridManifest, canonical_package_digest, encode_manifest
from tools.hybrid.pack import pack_hybrid_macbinary
from tools.hybrid.rsrc import build_macbinary, build_resource_fork, get_resource, parse_macbinary, parse_resource_fork, set_resource
from tools.hybrid.sign import generate_keypair, sign_macbinary_bytes
from tools.hybrid.wasm_fixtures import (
    ABI_VERSION_V10,
    FUNCTYPE,
    I32,
    VOID,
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
    build_fixture_wasm,
)


def _is_ok(rep: tuple[int, int, int, int]) -> bool:
    return (rep[0] & 0xFFFF8000) == REPLY_OK_TAG


def _is_err(rep: tuple[int, int, int, int], code: int) -> bool:
    return rep[0] == (REPLY_ERR_TAG | code)


def _evt_kind(rep: tuple[int, int, int, int]) -> int:
    return rep[0] & 0x7FFF


def _v10_frame(op: int, **kwargs) -> bytes:
    return encode_frame(op, proto_major=PROTO_MAJOR_V10, proto_minor=PROTO_MINOR_V10, **kwargs)


def _make_base_macbinary(pef: bytes, name: str = "TestApp") -> bytes:
    name_b = name.encode("ascii")
    member_size = (42 + 1 + len(name_b) + 3) & ~3
    cfrg_hdr = struct.pack(">IIIIIIII", 0, 0, 1, 0, 0, 0, 0, 1)
    cfrg_mem = struct.pack(
        ">4sIIIIhBBIIIHHH",
        b"pwpc", 0, 0, 0, 0, 0, 1, 1, 0, 0, 0, 0, 0, member_size,
    ) + bytes([len(name_b)]) + name_b
    cfrg = cfrg_hdr + cfrg_mem.ljust(member_size, b"\x00")
    rsrc = build_resource_fork(set_resource([], b"cfrg", 0, cfrg))
    hdr = bytearray(128)
    hdr[65:69] = b"APPL"
    hdr[69:73] = b"TsAp"
    return build_macbinary(bytes(hdr), name=name, data_fork=pef, rsrc_fork=rsrc)


def _build_stream_wasm(*, export_len: int = 140000, with_tiles: bool = False) -> bytes:
    """Build a valid zero-import 1.0 Wasm module supporting sh_stream_commit + sh_stream_export."""
    type_list = [
        bytes([FUNCTYPE]) + _vec([]) + _vec([bytes([I32])]),
        bytes([FUNCTYPE]) + _vec([bytes([I32])]) + _vec([bytes([I32])]),
        bytes([FUNCTYPE]) + _vec([bytes([I32]), bytes([I32])]) + _vec([]),
        bytes([FUNCTYPE]) + _vec([bytes([I32])] * 6) + _vec([bytes([I32])]),
        bytes([FUNCTYPE]) + _vec([bytes([I32])] * 8) + _vec([bytes([I32])]),
        bytes([FUNCTYPE]) + _vec([bytes([I32])] * 5) + _vec([bytes([I32])]),
    ]
    func_idxs = [b"\x00", b"\x01", b"\x02", b"\x03", b"\x01", b"\x04", b"\x05"]
    if with_tiles:
        type_list.append(bytes([FUNCTYPE]) + _vec([bytes([I32])] * 7) + _vec([bytes([I32])]))
        func_idxs.append(b"\x06")

    exps = [
        _name("memory") + b"\x02" + _uleb128(0),
        _name("sh_abi_version") + b"\x00" + _uleb128(0),
        _name("sh_alloc") + b"\x00" + _uleb128(1),
        _name("sh_free") + b"\x00" + _uleb128(2),
        _name("sh_dispatch") + b"\x00" + _uleb128(3),
        _name("sh_close") + b"\x00" + _uleb128(4),
        _name("sh_stream_commit") + b"\x00" + _uleb128(5),
        _name("sh_stream_export") + b"\x00" + _uleb128(6),
    ]
    if with_tiles:
        exps.append(_name("sh_render_tile") + b"\x00" + _uleb128(7))

    code_commit = b"".join([
        _local_get(6), _local_get(1), b"\x3a\x00\x00",
        _local_get(6), _local_get(3), b"\x3a\x00\x01",
        _local_get(6), _local_get(5), _s32(24), b"\x76", b"\x3a\x00\x02",
        _local_get(6), _local_get(5), _s32(16), b"\x76", b"\x3a\x00\x03",
        _local_get(6), _local_get(5), _s32(8), b"\x76", b"\x3a\x00\x04",
        _local_get(6), _local_get(5), b"\x3a\x00\x05",
        _local_get(6), _local_get(4), b"\x2d\x00\x00", b"\x3a\x00\x06",
        _local_get(6), _local_get(4), _local_get(5), b"\x6a", _s32(1), b"\x6b", b"\x2d\x00\x00", b"\x3a\x00\x07",
        _s32(8),
    ])
    code_export = b"".join([
        _s32(export_len), b"\x10\x01", _local_set(5),
        _s32(0), _local_set(6),
        b"\x02", bytes([VOID]),
        b"\x03", bytes([VOID]),
        _local_get(6), _s32(export_len), b"\x4f", b"\x0d\x01",
        _local_get(5), _local_get(6), b"\x6a",
        _local_get(6), _s32(0xFF), b"\x71",
        b"\x3a\x00\x00",
        _local_get(6), _s32(1), b"\x6a", _local_set(6),
        b"\x0c\x00",
        b"\x0b",
        b"\x0b",
        _local_get(4), _s32(export_len), b"\x36\x02\x00",
        _local_get(5),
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
        _func_body([], _s32(64) + _global_set(0) + _s32(0)),
        _func_body([], code_commit),
        _func_body([(2, I32)], code_export),
    ]
    if with_tiles:
        bodies.append(_func_body([], _s32(0)))
    return (
        WASM_MAGIC_VERSION
        + _section(1, _vec(type_list))
        + _section(3, _vec(func_idxs))
        + _section(5, _vec([b"\x01" + _uleb128(8) + _uleb128(16)]))
        + _section(6, _vec([bytes([I32, 0x01]) + _s32(64) + b"\x0b"]))
        + _section(7, _vec(exps))
        + _section(10, _vec(bodies))
    )


def _stream_open_commit_raw(
    host: SimulatedHybridHost,
    mem: GuestMemory,
    m_bytes: bytes,
    pef: bytes,
    payload: bytes,
) -> tuple[int, int, tuple[int, int, int, int]]:
    mem.write(mem.base, m_bytes)
    rep = host.handle(
        _v10_frame(
            OP_OPEN_BEGIN,
            boot_epoch=host.boot_epoch,
            request_id=1,
            payload=struct.pack(">IIII", mem.base, len(m_bytes), len(pef), len(payload)),
        ),
        mem,
    )
    assert _is_ok(rep), rep
    sid, sgen = rep[1], rep[2]
    req_id = 2
    for flag, data in ((0, pef), (1, payload)):
        off = 0
        while off < len(data):
            chunk = data[off : off + MAX_CHUNK_BYTES]
            mem.write(mem.base + 1024, chunk)
            r = host.handle(
                _v10_frame(
                    OP_OPEN_CHUNK,
                    flags=flag,
                    boot_epoch=host.boot_epoch,
                    session_id=sid,
                    session_gen=sgen,
                    request_id=req_id,
                    payload=struct.pack(">III", off, mem.base + 1024, len(chunk)),
                ),
                mem,
            )
            assert _is_ok(r), r
            off += len(chunk)
            req_id += 1
    commit = host.handle(
        _v10_frame(
            OP_OPEN_COMMIT,
            boot_epoch=host.boot_epoch,
            session_id=sid,
            session_gen=sgen,
            request_id=req_id,
        ),
        mem,
    )
    return sid, sgen, commit


def _open_session_v10(
    host: SimulatedHybridHost,
    mem: GuestMemory,
    pef: bytes,
    payload: bytes,
    pkg_id: str,
    *,
    optional_features: int = 0,
) -> tuple[int, int, int, str]:
    pef_len = len(pef)
    m = HybridManifest(
        pef_length=pef_len,
        payload_offset=(pef_len + 7) & ~7,
        payload_length=len(payload),
        pef_sha256=hashlib.sha256(pef).digest(),
        payload_sha256=hashlib.sha256(payload).digest(),
        package_id=pkg_id,
        app_version="1.0.0",
        optional_features=optional_features,
    )
    m_bytes = encode_manifest(m)
    digest = canonical_package_digest(m_bytes)
    host.set_approval(digest, "approved")
    sid, sgen, commit = _stream_open_commit_raw(host, mem, m_bytes, pef, payload)
    assert _is_ok(commit), commit
    ready = host.handle(
        _v10_frame(
            OP_POLL,
            boot_epoch=host.boot_epoch,
            session_id=sid,
            session_gen=sgen,
            request_id=999,
            payload=struct.pack(">II", mem.base + 4096, 64),
        ),
        mem,
    )
    assert _evt_kind(ready) == EVT_OPEN_READY and ready[2] == MODULE_ABI_V10, ready
    return sid, sgen, 1000, digest


class SimHostV10Tests(unittest.TestCase):
    def setUp(self) -> None:
        self.host = SimulatedHybridHost(boot_epoch=11, proto_major=1, proto_minor=0)
        self.mem = GuestMemory(size=512 * 1024, base=0x00100000)
        self.pef = b"Joy!peffpwpc" + b"\x00" * 64

    def tearDown(self) -> None:
        self.host.close()

    def test_gestalt_hello_and_no_legacy_v04_shim(self) -> None:
        self.assertEqual(self.host.gestalt(GESTALT_MAGIC_SEL), (0, GESTALT_MAGIC_VAL_V10))
        self.assertEqual(self.host.gestalt(GESTALT_CAPS_SEL), (0, GESTALT_CAPS_VAL))
        self.assertEqual(self.host.gestalt(GESTALT_KEY_SEL), (0, GESTALT_KEY_VAL_V10))

        hi = self.host.handle(_v10_frame(OP_HELLO, request_id=1), self.mem)
        self.assertTrue(_is_ok(hi))
        self.assertEqual(hi[1], MODULE_ABI_V10)
        self.assertEqual(hi[2], 11)
        self.assertEqual(hi[3], MAX_CHUNK_BYTES)

        bad_v04 = self.host.handle(encode_frame(OP_HELLO, proto_major=0, proto_minor=4), self.mem)
        self.assertTrue(_is_err(bad_v04, ERR_BAD_VERSION))

    def test_shsg_v1_trusted_publisher_revocation_and_kill_switch(self) -> None:
        core_wasm = build_fixture_wasm("echo_64k", abi_version=ABI_VERSION_V10)
        base_mb = _make_base_macbinary(self.pef)
        unsigned_mb, _ = pack_hybrid_macbinary(
            base_mb, core_wasm, package_id="org.example.signedapp", app_version="1.0.0"
        )
        with tempfile.TemporaryDirectory(prefix="shsg-sim-") as td:
            key_good = Path(td) / "good.pem"
            key_other = Path(td) / "other.pem"
            gen_good = generate_keypair(key_good, publisher_id="org.example.Publisher_1")
            generate_keypair(key_other, publisher_id="org.example.Publisher_1")

            signed_good, _ = sign_macbinary_bytes(
                unsigned_mb, private_key_pem=key_good, publisher_id="org.example.Publisher_1"
            )
            mb = parse_macbinary(signed_good, strict_length=True)
            man_bytes = get_resource(parse_resource_fork(mb.rsrc_fork)[1], b"ShHM", 128).data
            pay_off = struct.unpack_from(">I", man_bytes, 36)[0]
            pay_len = struct.unpack_from(">I", man_bytes, 40)[0]
            pef = mb.data_fork[: len(self.pef)]
            payload = mb.data_fork[pay_off : pay_off + pay_len]

            # 1. Trusted publisher succeeds without a per-digest entry.
            self.host.add_trusted_publisher("org.example.Publisher_1", gen_good["pubkey_sha256"])
            sid, sgen, commit = _stream_open_commit_raw(self.host, self.mem, man_bytes, pef, payload)
            self.assertTrue(_is_ok(commit), commit)
            self.host.handle(_v10_frame(OP_CLOSE, boot_epoch=11, session_id=sid, session_gen=sgen, request_id=99), self.mem)

            # 2. Signed with wrong key fails UNAPPROVED.
            signed_wrong, _ = sign_macbinary_bytes(
                unsigned_mb, private_key_pem=key_other, publisher_id="org.example.Publisher_1"
            )
            wmb = parse_macbinary(signed_wrong, strict_length=True)
            wman = get_resource(parse_resource_fork(wmb.rsrc_fork)[1], b"ShHM", 128).data
            wpay_len = struct.unpack_from(">I", wman, 40)[0]
            wpay = wmb.data_fork[pay_off : pay_off + wpay_len]
            _, _, wcommit = _stream_open_commit_raw(self.host, self.mem, wman, pef, wpay)
            self.assertTrue(_is_err(wcommit, ERR_UNAPPROVED), wcommit)

            # 3. Corrupted SHSG block magic fails MALFORMED.
            bad_payload = bytearray(payload)
            bad_payload[-1] ^= 0x55
            # Corrupting signature byte (valid framing) -> UNAPPROVED.
            _, _, bsig = _stream_open_commit_raw(self.host, self.mem, man_bytes, pef, bytes(bad_payload))
            self.assertTrue(_is_err(bsig, ERR_UNAPPROVED), bsig)
            sig_off = struct.unpack_from(">I", man_bytes, 212)[0] - pay_off
            bad_magic = bytearray(payload)
            bad_magic[sig_off] = ord("X")
            _, _, bmag = _stream_open_commit_raw(self.host, self.mem, man_bytes, pef, bytes(bad_magic))
            self.assertTrue(_is_err(bmag, ERR_MALFORMED), bmag)

            # 4. Revoked publisher overrides trusted_publishers AND per-digest entries.
            digest = canonical_package_digest(man_bytes)
            self.host.set_approval(digest, "approved")
            self.host.revoke_publisher(gen_good["pubkey_sha256"].upper())
            _, _, rcommit = _stream_open_commit_raw(self.host, self.mem, man_bytes, pef, payload)
            self.assertTrue(_is_err(rcommit, ERR_REVOKED), rcommit)

            # 5. Kill switch blocks all launches immediately with ERR_DISABLED.
            self.host.kill_switch = True
            _, _, kcommit = _stream_open_commit_raw(self.host, self.mem, man_bytes, pef, payload)
            self.assertTrue(_is_err(kcommit, ERR_DISABLED), kcommit)

    @unittest.skipUnless(DEFAULT_JSC_PATH.is_file(), "macOS JavaScriptCore jsc not available")
    def test_upload_binding_and_download_credit_pacing_feat2_and_feat3(self) -> None:
        for feat in (FEAT_STREAMS, FEAT_KNOWN_MASK):
            with self.subTest(optional_features=feat):
                wasm = _build_stream_wasm(export_len=140000, with_tiles=bool(feat & FEAT_VIEWPORT_TILES))
                sid, sgen, req_id, _ = _open_session_v10(
                    self.host, self.mem, self.pef, wasm, f"dev.sheepstation.v10.f{feat}",
                    optional_features=feat,
                )
                meta_addr = self.mem.base + 2048
                data_addr = self.mem.base + 8192
                sha_addr = self.mem.base + 16384
                out_addr = self.mem.base + 32768

                over_meta = self.host.handle(
                    _v10_frame(
                        OP_STREAM_BEGIN, flags=0, boot_epoch=11, session_id=sid, session_gen=sgen,
                        request_id=req_id, doc_handle=1,
                        payload=struct.pack(">IIII", 7, 16, meta_addr, MAX_STREAM_META_BYTES + 1),
                    ),
                    self.mem,
                )
                self.assertTrue(_is_err(over_meta, ERR_MALFORMED))
                req_id += 1

                meta = b"META!"
                upload = bytes(range(256)) + b"XYZ"
                self.mem.write(meta_addr, meta)
                self.mem.write(data_addr, upload)
                self.mem.write(sha_addr, hashlib.sha256(upload).digest())

                sb = self.host.handle(
                    _v10_frame(
                        OP_STREAM_BEGIN, flags=0, boot_epoch=11, session_id=sid, session_gen=sgen,
                        request_id=req_id, doc_handle=1,
                        payload=struct.pack(">IIII", 7, len(upload), meta_addr, len(meta)),
                    ),
                    self.mem,
                )
                self.assertTrue(_is_ok(sb))
                up_sid, init_cred, max_chk = sb[1], sb[2], sb[3]
                self.assertEqual(init_cred, STREAM_MAX_CREDITS)
                self.assertEqual(max_chk, MAX_CHUNK_BYTES)
                req_id += 1

                sc = self.host.handle(
                    _v10_frame(
                        OP_STREAM_CHUNK, flags=0, boot_epoch=11, session_id=sid, session_gen=sgen,
                        request_id=req_id,
                        payload=struct.pack(">IIII", up_sid, 0, data_addr, len(upload)),
                    ),
                    self.mem,
                )
                self.assertTrue(_is_ok(sc))
                req_id += 1

                scm = self.host.handle(
                    _v10_frame(
                        OP_STREAM_COMMIT, flags=0, boot_epoch=11, session_id=sid, session_gen=sgen,
                        request_id=req_id, doc_handle=1,
                        payload=struct.pack(">II", up_sid, sha_addr),
                    ),
                    self.mem,
                )
                self.assertTrue(_is_ok(scm))
                req_id += 1

                rep = self.host.handle(
                    _v10_frame(
                        OP_POLL, boot_epoch=11, session_id=sid, session_gen=sgen,
                        request_id=req_id, payload=struct.pack(">II", out_addr, 64),
                    ),
                    self.mem,
                )
                self.assertEqual(_evt_kind(rep), EVT_JOB_REPLY)
                self.assertEqual(
                    self.mem.read(out_addr, 8),
                    bytes([7, len(meta)]) + struct.pack(">I", len(upload)) + bytes([upload[0], upload[-1]]),
                )
                req_id += 1

                db = self.host.handle(
                    _v10_frame(
                        OP_STREAM_BEGIN, flags=1, boot_epoch=11, session_id=sid, session_gen=sgen,
                        request_id=req_id, doc_handle=1,
                        payload=struct.pack(">IIII", 3, 0, meta_addr, len(meta)),
                    ),
                    self.mem,
                )
                self.assertTrue(_is_ok(db))
                dl_sid = db[1]
                req_id += 1

                cr = self.host.handle(
                    _v10_frame(
                        OP_POLL, boot_epoch=11, session_id=sid, session_gen=sgen,
                        request_id=req_id, payload=struct.pack(">II", out_addr, 64),
                    ),
                    self.mem,
                )
                self.assertEqual(_evt_kind(cr), EVT_STREAM_CREDIT)
                self.assertEqual(cr[2], 140000)
                req_id += 1

                busy = self.host.handle(
                    _v10_frame(
                        OP_STREAM_CHUNK, flags=1, boot_epoch=11, session_id=sid, session_gen=sgen,
                        request_id=req_id, payload=struct.pack(">IIII", dl_sid, 1, 0, 0),
                    ),
                    self.mem,
                )
                self.assertTrue(_is_err(busy, ERR_BUSY))
                req_id += 1

                received = bytearray()
                c0 = self.host.handle(
                    _v10_frame(
                        OP_POLL, boot_epoch=11, session_id=sid, session_gen=sgen,
                        request_id=req_id, payload=struct.pack(">II", out_addr, MAX_CHUNK_BYTES),
                    ),
                    self.mem,
                )
                self.assertEqual(_evt_kind(c0), EVT_STREAM_CHUNK)
                received.extend(self.mem.read(out_addr, c0[3]))
                req_id += 1

                grant1 = self.host.handle(
                    _v10_frame(
                        OP_STREAM_CHUNK, flags=1, boot_epoch=11, session_id=sid, session_gen=sgen,
                        request_id=req_id, payload=struct.pack(">IIII", dl_sid, 1, 0, 0),
                    ),
                    self.mem,
                )
                self.assertTrue(_is_ok(grant1))
                req_id += 1

                for exp_seq in range(1, 5):
                    ck = self.host.handle(
                        _v10_frame(
                            OP_POLL, boot_epoch=11, session_id=sid, session_gen=sgen,
                            request_id=req_id, payload=struct.pack(">II", out_addr, MAX_CHUNK_BYTES),
                        ),
                        self.mem,
                    )
                    self.assertEqual(_evt_kind(ck), EVT_STREAM_CHUNK)
                    self.assertEqual((ck[1], ck[2]), (dl_sid, exp_seq))
                    received.extend(self.mem.read(out_addr, ck[3]))
                    req_id += 1

                expected_dl = bytes(i & 0xFF for i in range(140000))
                self.assertEqual(bytes(received), expected_dl)
                dl_sha = hashlib.sha256(received).digest()
                self.mem.write(sha_addr, dl_sha)

                dcm = self.host.handle(
                    _v10_frame(
                        OP_STREAM_COMMIT, flags=1, boot_epoch=11, session_id=sid, session_gen=sgen,
                        request_id=req_id, doc_handle=1,
                        payload=struct.pack(">II", dl_sid, sha_addr),
                    ),
                    self.mem,
                )
                self.assertTrue(_is_ok(dcm))
                req_id += 1

                drep = self.host.handle(
                    _v10_frame(
                        OP_POLL, boot_epoch=11, session_id=sid, session_gen=sgen,
                        request_id=req_id, payload=struct.pack(">II", out_addr, 64),
                    ),
                    self.mem,
                )
                self.assertEqual(_evt_kind(drep), EVT_JOB_REPLY)
                self.assertEqual((drep[1], drep[2], drep[3]), (dl_sid, 140000, 32))
                self.assertEqual(self.mem.read(out_addr, 32), dl_sha)

                self.host.handle(
                    _v10_frame(OP_CLOSE, boot_epoch=11, session_id=sid, session_gen=sgen, request_id=req_id + 1),
                    self.mem,
                )

    def test_download_unapproved_without_feat2_and_cancel(self) -> None:
        core_wasm = build_fixture_wasm("echo_64k", abi_version=ABI_VERSION_V10)
        sid, sgen, req_id, _ = _open_session_v10(
            self.host, self.mem, self.pef, core_wasm, "dev.sheepstation.v10.core",
            optional_features=0,
        )
        deny = self.host.handle(
            _v10_frame(
                OP_STREAM_BEGIN, flags=1, boot_epoch=11, session_id=sid, session_gen=sgen,
                request_id=req_id, doc_handle=1, payload=struct.pack(">IIII", 1, 0, 0, 0),
            ),
            self.mem,
        )
        self.assertTrue(_is_err(deny, ERR_UNAPPROVED))

        ub = self.host.handle(
            _v10_frame(
                OP_STREAM_BEGIN, flags=0, boot_epoch=11, session_id=sid, session_gen=sgen,
                request_id=req_id + 1, doc_handle=1, payload=struct.pack(">IIII", 1, 64, 0, 0),
            ),
            self.mem,
        )
        usid = ub[1]
        can = self.host.handle(
            _v10_frame(
                OP_CANCEL, boot_epoch=11, session_id=sid, session_gen=sgen,
                request_id=req_id + 2, payload=struct.pack(">I", usid),
            ),
            self.mem,
        )
        self.assertTrue(_is_ok(can))
        self.assertEqual((can[1], can[2]), (usid, 1))


if __name__ == "__main__":
    unittest.main()
