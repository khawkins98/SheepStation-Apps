"""Simulated SheepStation Hybrid Applications 0.2/0.3/0.4 host broker for conformance tests."""
from __future__ import annotations

from collections import deque
from dataclasses import dataclass, field
import hashlib
from pathlib import Path
import struct
import subprocess
import tempfile

from tools.hybrid.manifest import (
    canonical_package_digest_bytes,
    decode_manifest,
    wasm_payload_length,
)
from tools.hybrid.sign import parse_shsg_v1, verify_shsg_v1_signature
from tools.hybrid.verify import validate_wasm_exports_for_features


# Pinned discovery & wire constants.
GESTALT_MAGIC_SEL = 0x53684862  # 'ShHb'
GESTALT_CAPS_SEL = 0x53684863   # 'ShHc'
GESTALT_KEY_SEL = 0x5368486B    # 'ShHk'

PROTO_MAJOR = 0
PROTO_MINOR = 3
PROTO_MINOR_V04 = 4
PROTO_MAJOR_V10 = 1
PROTO_MINOR_V10 = 0
PROTO_MINOR_V11 = 1
MODULE_ABI_V10 = 0x00010000
MODULE_ABI_V11 = 0x00010001
GESTALT_MAGIC_VAL = 0x53480003
GESTALT_MAGIC_VAL_V04 = 0x53480004
GESTALT_MAGIC_VAL_V10 = 0x53480100
GESTALT_MAGIC_VAL_V11 = 0x53480101
CAP_DISCOVERY = 0x0001
CAP_PKG_STREAM = 0x0002
CAP_DOC_STREAM = 0x0004
CAP_VIEWPORT_TILES = 0x0008
CAP_SHM_SURFACE = 0x0010
CAP_DIAG_ERR = 0x0020
GESTALT_CAPS_VAL = 0x4859000F
GESTALT_CAPS_VAL_V11 = 0x4859003F
GESTALT_KEY_VAL = GESTALT_MAGIC_VAL ^ GESTALT_CAPS_VAL ^ GESTALT_MAGIC_SEL
GESTALT_KEY_VAL_V04 = GESTALT_MAGIC_VAL_V04 ^ GESTALT_CAPS_VAL ^ GESTALT_MAGIC_SEL
GESTALT_KEY_VAL_V10 = GESTALT_MAGIC_VAL_V10 ^ GESTALT_CAPS_VAL ^ GESTALT_MAGIC_SEL
GESTALT_KEY_VAL_V11 = GESTALT_MAGIC_VAL_V11 ^ GESTALT_CAPS_VAL_V11 ^ GESTALT_MAGIC_SEL
assert GESTALT_KEY_VAL == 0x4879486E
assert GESTALT_KEY_VAL_V04 == 0x48794869
assert GESTALT_KEY_VAL_V10 == 0x4879496D

FEAT_VIEWPORT_TILES = 0x0001
FEAT_STREAMS = 0x0002
FEAT_KNOWN_MASK = 0x0003
FEAT_SURFACE = 0x0004
FEAT_V11_KNOWN_MASK = 0x0007
MAX_STREAM_META_BYTES = 4096
STREAM_MAX_CREDITS = 4
MAX_STREAM_RESP_BYTES = 65536
MAX_DIAG_ERR_BYTES = 256

WIRE_PREFIX = b"[SHEEP-HYBRID]"
WIRE_HDR_STRUCT = struct.Struct(">HHHHIIIIIIII")
WIRE_MIN_LEN = len(WIRE_PREFIX) + WIRE_HDR_STRUCT.size  # 54 bytes

OP_HELLO = 0x0001
OP_OPEN_BEGIN = 0x0002
OP_OPEN_CHUNK = 0x0003
OP_OPEN_COMMIT = 0x0004
OP_SUBMIT = 0x0005
OP_POLL = 0x0006
OP_STREAM_BEGIN = 0x0007
OP_STREAM_CHUNK = 0x0008
OP_STREAM_COMMIT = 0x0009
OP_VIEWPORT_OPEN = 0x000A
OP_TILE_ACK = 0x000B
OP_CANCEL = 0x000C
OP_CLOSE = 0x000D
OP_RENDER_TILE = 0x000E
OP_SURFACE_OPEN = 0x000F
OP_SURFACE_RENDER = 0x0010
OP_SURFACE_ACQUIRE = 0x0011
OP_GET_LAST_ERROR = 0x0012

REPLY_OK_TAG = 0x53480000
REPLY_ERR_TAG = 0x53488000

ERR_DISABLED = 1
ERR_BAD_VERSION = 2
ERR_MALFORMED = 3
ERR_STALE_EPOCH = 4
ERR_STALE_SESSION = 5
ERR_BUSY = 6
ERR_OVERFLOW = 7
ERR_UNAPPROVED = 8
ERR_FORBIDDEN_MEM = 9
ERR_TIMEOUT = 10
ERR_CANCELLED = 11
ERR_INTERNAL = 12
ERR_REVOKED = 13
ERR_PENDING_APPROVAL = 14
ERR_STALE_REV = 15
ERR_WORKER_TRAP = 16
ERR_WORKER_EXITED = 17
ERR_QUOTA_EXCEEDED = 18
ERR_NO_DATA = 19

EVT_JOB_REPLY = 1
EVT_JOB_ERROR = 2
EVT_TILE_FRAME = 3
EVT_STREAM_CREDIT = 4
EVT_STREAM_CHUNK = 5
EVT_OPEN_READY = 6
EVT_SESSION_CLOSED = 7

MAX_CHUNK_BYTES = 32768
MAX_POLL_CAP = 262144
DEFAULT_MAX_UPLOAD_BYTES = 32 * 1024 * 1024
MAX_PEF_BYTES = 16 * 1024 * 1024
RETRY_WINDOW_SIZE = 32
DEFAULT_JSC_PATH = Path("/System/Library/Frameworks/JavaScriptCore.framework/Versions/A/Helpers/jsc")


def ok_reply(code: int = 0, d1: int = 0, d2: int = 0, d3: int = 0) -> tuple[int, int, int, int]:
    return (REPLY_OK_TAG | (code & 0x7FFF), d1 & 0xFFFFFFFF, d2 & 0xFFFFFFFF, d3 & 0xFFFFFFFF)


def err_reply(code: int, d1: int = 0, d2: int = 0, d3: int = 0) -> tuple[int, int, int, int]:
    return (REPLY_ERR_TAG | (code & 0x7FFF), d1 & 0xFFFFFFFF, d2 & 0xFFFFFFFF, d3 & 0xFFFFFFFF)


def encode_frame(
    op: int,
    *,
    flags: int = 0,
    boot_epoch: int = 0,
    session_id: int = 0,
    session_gen: int = 0,
    viewport_gen: int = 0,
    request_id: int = 0,
    doc_handle: int = 0,
    expected_rev: int = 0,
    payload: bytes = b"",
    proto_major: int = PROTO_MAJOR,
    proto_minor: int = PROTO_MINOR,
) -> bytes:
    hdr = WIRE_HDR_STRUCT.pack(
        proto_major,
        proto_minor,
        op,
        flags,
        boot_epoch,
        session_id,
        session_gen,
        viewport_gen,
        request_id,
        doc_handle,
        expected_rev,
        len(payload),
    )
    return WIRE_PREFIX + hdr + payload


class GuestMemory:
    """Simple bounds-checked flat guest memory arena for simulated host calls."""

    def __init__(self, size: int = 1024 * 1024, base: int = 0x00100000) -> None:
        self.base = base
        self.buf = bytearray(size)

    def write(self, addr: int, data: bytes) -> None:
        off = addr - self.base
        if off < 0 or off + len(data) > len(self.buf):
            raise MemoryError(f"Guest write out of bounds: addr=0x{addr:x} len={len(data)}")
        self.buf[off : off + len(data)] = data

    def read(self, addr: int, length: int) -> bytes | None:
        if length < 0:
            return None
        off = addr - self.base
        if off < 0 or off + length > len(self.buf):
            return None
        return bytes(self.buf[off : off + length])

    def write_checked(self, addr: int, data: bytes) -> bool:
        off = addr - self.base
        if off < 0 or off + len(data) > len(self.buf):
            return False
        self.buf[off : off + len(data)] = data
        return True


@dataclass
class _StreamState:
    stream_id: int
    direction: int  # 0=upload, 1=download
    stream_kind: int
    total_bytes: int
    doc_handle: int = 0
    meta: bytes = b""
    next_seq: int = 0
    received: bytearray = field(default_factory=bytearray)
    expected_download: bytes = b""
    download_sha256: bytes = b""
    download_offset: int = 0
    delivered_bytes: int = 0
    credit_bytes: int = 0
    credits_avail: int = 0
    window_outstanding: int = 0
    cancelled: bool = False


@dataclass
class _ViewportState:
    viewport_gen: int
    width: int
    height: int
    tile_size: int
    max_inflight: int
    next_tile_seq: int = 1
    inflight: set[int] = field(default_factory=set)
    acked: list[int] = field(default_factory=list)


@dataclass
class _SurfaceState:
    surface_gen: int
    width: int
    height: int
    seq: int = 0
    pixels: bytes = b""


@dataclass
class _SessionState:
    session_id: int
    session_gen: int
    manifest_bytes: bytes
    manifest_pef_len: int
    manifest_payload_len: int
    pef_sha256: bytes
    payload_sha256: bytes
    canonical_digest: str
    canonical_digest_bytes: bytes = b""
    wasm_len: int = 0
    sig_offset: int = 0
    sig_length: int = 0
    required_features: int = 0
    optional_features: int = 0
    pef_buf: bytearray = field(default_factory=bytearray)
    payload_buf: bytearray = field(default_factory=bytearray)
    state: str = "streaming"  # streaming | pending_approval | opening | ready | closed
    events: deque[tuple[int, int, int, int, bytes]] = field(default_factory=deque)
    dedup: dict[int, tuple[tuple[int, bytes], tuple[int, int, int, int]]] = field(default_factory=dict)
    dedup_order: deque[int] = field(default_factory=deque)
    doc_revs: dict[int, int] = field(default_factory=dict)
    streams: dict[int, _StreamState] = field(default_factory=dict)
    next_stream_id: int = 1
    viewport: _ViewportState | None = None
    next_viewport_gen: int = 1
    next_render_tile_seq: int = 1
    surface: _SurfaceState | None = None
    next_surface_gen: int = 1
    last_diag_code: int = 0
    last_diag_msg: str = ""
    cancelled_reqs: set[int] = field(default_factory=set)
    worker_alive: bool = False
    wasm_path: Path | None = None


class SimulatedHybridHost:
    """In-process reference implementation of the SheepStation 0.2/0.3/0.4 broker contract."""

    def __init__(
        self,
        *,
        enabled: bool = True,
        boot_epoch: int = 1,
        proto_major: int = PROTO_MAJOR_V10,
        proto_minor: int = PROTO_MINOR_V10,
        allow_tiles: bool = True,
        kill_switch: bool = False,
        max_upload_bytes: int = DEFAULT_MAX_UPLOAD_BYTES,
        jsc_timeout_s: float = 0.5,
        jsc_path: Path = DEFAULT_JSC_PATH,
    ) -> None:
        if (proto_major, proto_minor) not in ((0, 2), (0, 3), (0, 4), (1, 0), (1, 1)):
            raise ValueError(f"Unsupported simulated protocol: {proto_major}.{proto_minor}")
        self.enabled = enabled
        self.boot_epoch = boot_epoch
        self.proto_major = proto_major
        self.proto_minor = proto_minor
        self.allow_tiles = allow_tiles
        self.kill_switch = kill_switch
        self.max_upload_bytes = max_upload_bytes
        self.jsc_timeout_s = jsc_timeout_s
        self.jsc_path = jsc_path
        self.approvals: dict[str, str] = {}  # canonical_package_digest -> approved|unapproved|revoked|pending
        self.tile_approvals: dict[str, bool] = {}  # optional per-digest allow_tiles override
        self.trusted_publishers: dict[tuple[str, str], dict] = {}
        self.revoked_publishers: set[str] = set()
        self._sessions: dict[int, _SessionState] = {}
        self._next_session_id = 1
        self._next_session_gen = 1
        self._last_diag_code = 0
        self._last_diag_msg = ""
        self._tmpdir = tempfile.TemporaryDirectory(prefix="ss-simhost-")

    def _is_v11_plus(self) -> bool:
        return (self.proto_major, self.proto_minor) >= (1, 1)

    def _is_v04_plus(self) -> bool:
        return (self.proto_major, self.proto_minor) >= (0, 4)

    def _is_v03_plus(self) -> bool:
        return (self.proto_major, self.proto_minor) >= (0, 3)

    def _module_abi_int(self) -> int:
        if (self.proto_major, self.proto_minor) == (1, 1):
            return MODULE_ABI_V11
        if (self.proto_major, self.proto_minor) == (1, 0):
            return MODULE_ABI_V10
        return (self.proto_major << 16) | self.proto_minor

    def _caps_val(self) -> int:
        return GESTALT_CAPS_VAL_V11 if self._is_v11_plus() else GESTALT_CAPS_VAL

    def _magic_val(self) -> int:
        return 0x53480000 | (self.proto_major << 8) | self.proto_minor

    def _key_val(self) -> int:
        return self._magic_val() ^ self._caps_val() ^ GESTALT_MAGIC_SEL

    def _tiles_allowed(self, s: _SessionState) -> bool:
        if s.canonical_digest in self.tile_approvals:
            return self.tile_approvals[s.canonical_digest]
        return self.allow_tiles

    def _open_ready_event(self, s: _SessionState) -> tuple[int, int, int, int, bytes]:
        if self._is_v03_plus():
            return (EVT_OPEN_READY, s.session_id, self._module_abi_int(), 0, b"")
        return (EVT_OPEN_READY, s.session_id, 0, s.session_gen, b"")

    def _session_closed_event(self, s: _SessionState, err_code: int = 0) -> tuple[int, int, int, int, bytes]:
        if self._is_v03_plus():
            return (EVT_SESSION_CLOSED, s.session_id, err_code, 0, b"")
        return (EVT_SESSION_CLOSED, s.session_id, err_code, s.session_gen, b"")

    def close(self) -> None:
        self._sessions.clear()
        self._tmpdir.cleanup()

    def set_approval(
        self,
        canonical_digest: str,
        status: str,
        *,
        allow_tiles: bool | None = None,
    ) -> None:
        if status not in ("approved", "unapproved", "revoked", "pending"):
            raise ValueError(f"Invalid approval status: {status!r}")
        self.approvals[canonical_digest] = status
        if allow_tiles is not None:
            self.tile_approvals[canonical_digest] = allow_tiles

    def add_trusted_publisher(
        self,
        publisher_id: str,
        pubkey_sha256: str,
        *,
        allow_tiles: bool = True,
    ) -> None:
        self.trusted_publishers[(publisher_id, pubkey_sha256.lower())] = {
            "publisher_id": publisher_id,
            "pubkey_sha256": pubkey_sha256.lower(),
            "allow_tiles": allow_tiles,
        }

    def revoke_publisher(self, publisher_id_or_pubkey_sha256: str) -> None:
        val = publisher_id_or_pubkey_sha256
        if len(val) == 64 and all(c in "0123456789abcdefABCDEF" for c in val):
            val = val.lower()
        self.revoked_publishers.add(val)

    def approve_pending(self, canonical_digest: str) -> int:
        """Transition a pending approval to approved and emit OPEN_READY to waiting sessions."""
        self.approvals[canonical_digest] = "approved"
        woken = 0
        for s in self._sessions.values():
            if s.canonical_digest == canonical_digest and s.state == "pending_approval":
                s.state = "opening"
                s.events.append(self._open_ready_event(s))
                woken += 1
        return woken

    def reboot(self) -> int:
        """Bump boot_epoch and invalidate all active sessions."""
        self.boot_epoch += 1
        self._sessions.clear()
        return self.boot_epoch

    def gestalt(self, selector: int) -> tuple[int, int]:
        if not self.enabled:
            return (-5551, 0)
        if selector == GESTALT_MAGIC_SEL:
            return (0, self._magic_val())
        if selector == GESTALT_CAPS_SEL:
            return (0, self._caps_val())
        if selector == GESTALT_KEY_SEL:
            return (0, self._key_val())
        return (-5551, 0)

    def _dedup_get(
        self, s: _SessionState, req_id: int, op: int, payload: bytes
    ) -> tuple[bool, tuple[int, int, int, int] | None]:
        if req_id == 0:
            return False, None
        entry = s.dedup.get(req_id)
        if entry is None:
            return False, None
        prev_key, prev_reply = entry
        if prev_key != (op, payload):
            return True, err_reply(ERR_MALFORMED)
        return True, prev_reply

    def _dedup_put(
        self, s: _SessionState, req_id: int, op: int, payload: bytes, reply: tuple[int, int, int, int]
    ) -> None:
        if req_id == 0:
            return
        if req_id in s.dedup:
            return
        if len(s.dedup_order) >= RETRY_WINDOW_SIZE:
            old = s.dedup_order.popleft()
            s.dedup.pop(old, None)
        s.dedup_order.append(req_id)
        s.dedup[req_id] = ((op, payload), reply)

    def _validate_session(self, session_id: int, session_gen: int) -> _SessionState | None:
        s = self._sessions.get(session_id)
        if s is None or s.state == "closed" or s.session_gen != session_gen:
            return None
        return s

    def handle(self, frame: bytes, mem: GuestMemory) -> tuple[int, int, int, int]:
        if not self.enabled:
            return err_reply(ERR_DISABLED)
        if len(frame) < WIRE_MIN_LEN or not frame.startswith(WIRE_PREFIX):
            return err_reply(ERR_MALFORMED)

        (
            proto_major,
            proto_minor,
            op,
            flags,
            epoch,
            session_id,
            session_gen,
            viewport_gen,
            request_id,
            doc_handle,
            expected_rev,
            payload_len,
        ) = WIRE_HDR_STRUCT.unpack_from(frame, len(WIRE_PREFIX))

        payload = frame[WIRE_MIN_LEN:]
        if payload_len != len(payload):
            return err_reply(ERR_MALFORMED)
        if self._is_v11_plus():
            if proto_major != self.proto_major or proto_minor not in (0, 1):
                return err_reply(ERR_BAD_VERSION)
            if op >= OP_SURFACE_OPEN and proto_minor < 1:
                return err_reply(ERR_BAD_VERSION)
        elif (proto_major, proto_minor) != (self.proto_major, self.proto_minor):
            return err_reply(ERR_BAD_VERSION)

        if op == OP_HELLO:
            if flags != 0 or payload_len != 0 or epoch not in (0, self.boot_epoch):
                return err_reply(ERR_MALFORMED)
            return ok_reply(
                code=self._caps_val() & 0xFFFF,
                d1=(self.proto_major << 16) | self.proto_minor,
                d2=self.boot_epoch,
                d3=MAX_CHUNK_BYTES,
            )

        if epoch != self.boot_epoch:
            return err_reply(ERR_STALE_EPOCH)

        if op == OP_OPEN_BEGIN:
            return self._handle_open_begin(payload, mem)

        if op == OP_GET_LAST_ERROR and session_id == 0:
            return self._handle_get_last_error(None, payload, mem)

        s = self._validate_session(session_id, session_gen)
        if s is None:
            return err_reply(ERR_STALE_SESSION)

        # Retry deduplication window applies to non-POLL mutating requests.
        if op not in (OP_POLL, OP_SURFACE_ACQUIRE, OP_GET_LAST_ERROR):
            hit, cached = self._dedup_get(s, request_id, op, payload)
            if hit:
                assert cached is not None
                return cached

        if op == OP_OPEN_CHUNK:
            reply = self._handle_open_chunk(s, flags, payload, mem)
        elif op == OP_OPEN_COMMIT:
            reply = self._handle_open_commit(s, payload)
        elif op == OP_SUBMIT:
            reply = self._handle_submit(s, request_id, doc_handle, expected_rev, payload, mem)
        elif op == OP_POLL:
            return self._handle_poll(s, payload, mem)
        elif op == OP_STREAM_BEGIN:
            reply = self._handle_stream_begin(s, flags, doc_handle, payload, mem)
        elif op == OP_STREAM_CHUNK:
            reply = self._handle_stream_chunk(s, flags, payload, mem)
        elif op == OP_STREAM_COMMIT:
            reply = self._handle_stream_commit(s, flags, doc_handle, payload, mem)
        elif op == OP_VIEWPORT_OPEN:
            reply = self._handle_viewport_open(s, payload)
        elif op == OP_TILE_ACK:
            reply = self._handle_tile_ack(s, payload)
        elif op == OP_RENDER_TILE:
            reply = self._handle_render_tile(s, flags, viewport_gen, request_id, payload)
        elif op == OP_SURFACE_OPEN:
            reply = self._handle_surface_open(s, payload)
        elif op == OP_SURFACE_RENDER:
            reply = self._handle_surface_render(s, viewport_gen, request_id, doc_handle, payload)
        elif op == OP_SURFACE_ACQUIRE:
            return self._handle_surface_acquire(s, viewport_gen, payload, mem)
        elif op == OP_GET_LAST_ERROR:
            return self._handle_get_last_error(s, payload, mem)
        elif op == OP_CANCEL:
            reply = self._handle_cancel(s, payload)
        elif op == OP_CLOSE:
            reply = self._handle_close(s, payload)
        else:
            reply = err_reply(ERR_MALFORMED)

        self._dedup_put(s, request_id, op, payload, reply)
        return reply

    def _handle_open_begin(self, payload: bytes, mem: GuestMemory) -> tuple[int, int, int, int]:
        if len(payload) != 16:
            return err_reply(ERR_MALFORMED)
        manifest_addr, manifest_len, pef_len, pay_len = struct.unpack(">IIII", payload)
        if manifest_len != 220 or pef_len == 0 or pay_len == 0:
            return err_reply(ERR_MALFORMED)
        if pef_len > MAX_PEF_BYTES or pay_len > self.max_upload_bytes:
            return err_reply(ERR_QUOTA_EXCEEDED)
        m_bytes = mem.read(manifest_addr, manifest_len)
        if m_bytes is None:
            return err_reply(ERR_FORBIDDEN_MEM)
        try:
            exp_minor = None if self._is_v11_plus() else self.proto_minor
            manifest = decode_manifest(
                m_bytes, expected_major=self.proto_major, expected_minor=exp_minor
            )
            digest_bytes = canonical_package_digest_bytes(
                m_bytes, expected_major=self.proto_major, expected_minor=exp_minor
            )
            digest = digest_bytes.hex()
        except ValueError:
            return err_reply(ERR_MALFORMED)
        if manifest.pef_length != pef_len or manifest.payload_length != pay_len:
            return err_reply(ERR_MALFORMED)
        wasm_len = wasm_payload_length(manifest)

        sid = self._next_session_id
        sgen = self._next_session_gen
        self._next_session_id += 1
        self._next_session_gen += 1
        self._sessions[sid] = _SessionState(
            session_id=sid,
            session_gen=sgen,
            manifest_bytes=m_bytes,
            manifest_pef_len=pef_len,
            manifest_payload_len=pay_len,
            pef_sha256=manifest.pef_sha256,
            payload_sha256=manifest.payload_sha256,
            canonical_digest=digest,
            canonical_digest_bytes=digest_bytes,
            wasm_len=wasm_len,
            sig_offset=manifest.sig_offset,
            sig_length=manifest.sig_length,
            required_features=manifest.required_features,
            optional_features=manifest.optional_features,
        )
        return ok_reply(0, sid, sgen, MAX_CHUNK_BYTES)

    def _handle_open_chunk(
        self, s: _SessionState, flags: int, payload: bytes, mem: GuestMemory
    ) -> tuple[int, int, int, int]:
        if s.state != "streaming" or len(payload) != 12:
            return err_reply(ERR_MALFORMED)
        chunk_off, guest_addr, chunk_len = struct.unpack(">III", payload)
        if chunk_len == 0 or chunk_len > MAX_CHUNK_BYTES:
            return err_reply(ERR_OVERFLOW)
        is_payload = bool(flags & 1)
        target = s.payload_buf if is_payload else s.pef_buf
        expected_total = s.manifest_payload_len if is_payload else s.manifest_pef_len
        if chunk_off != len(target):
            return err_reply(ERR_MALFORMED)
        if chunk_off + chunk_len > expected_total:
            return err_reply(ERR_OVERFLOW)
        data = mem.read(guest_addr, chunk_len)
        if data is None:
            return err_reply(ERR_FORBIDDEN_MEM)
        target.extend(data)
        return ok_reply(0, len(target), 0, 0)

    def _handle_open_commit(self, s: _SessionState, payload: bytes) -> tuple[int, int, int, int]:
        if s.state != "streaming" or len(payload) != 0:
            return err_reply(ERR_MALFORMED)
        if len(s.pef_buf) != s.manifest_pef_len or len(s.payload_buf) != s.manifest_payload_len:
            return err_reply(ERR_MALFORMED)
        wasm_bytes = bytes(s.payload_buf[: s.wasm_len]) if s.wasm_len > 0 else bytes(s.payload_buf)
        if hashlib.sha256(s.pef_buf).digest() != s.pef_sha256:
            return err_reply(ERR_MALFORMED)
        if hashlib.sha256(wasm_bytes).digest() != s.payload_sha256:
            return err_reply(ERR_MALFORMED)
        if self._is_v04_plus():
            known_mask = FEAT_V11_KNOWN_MASK if self._is_v11_plus() else FEAT_KNOWN_MASK
            if (s.optional_features | s.required_features) & ~known_mask:
                return err_reply(ERR_MALFORMED)
            try:
                validate_wasm_exports_for_features(
                    wasm_bytes, s.optional_features, required_features=s.required_features
                )
            except ValueError:
                return err_reply(ERR_MALFORMED)

        # 1.0 OPEN_COMMIT precedence: kill switch -> SHSG/revocation -> per-digest -> trusted publisher.
        if self.kill_switch:
            s.state = "closed"
            return err_reply(ERR_DISABLED)

        has_valid_sig = False
        sig_pub_id = ""
        sig_pubkey_sha = ""
        if s.sig_length > 0:
            shsg_bytes = bytes(s.payload_buf[s.wasm_len : s.wasm_len + s.sig_length])
            try:
                parsed_sig = parse_shsg_v1(shsg_bytes)
            except ValueError:
                s.state = "closed"
                return err_reply(ERR_MALFORMED)
            if not verify_shsg_v1_signature(parsed_sig, s.canonical_digest_bytes):
                s.state = "closed"
                return err_reply(ERR_UNAPPROVED)
            has_valid_sig = True
            sig_pub_id = parsed_sig.publisher_id
            sig_pubkey_sha = parsed_sig.pubkey_sha256
            if sig_pub_id in self.revoked_publishers or sig_pubkey_sha in self.revoked_publishers:
                s.state = "closed"
                return err_reply(ERR_REVOKED)

        status = self.approvals.get(s.canonical_digest)
        if status == "revoked":
            s.state = "closed"
            return err_reply(ERR_REVOKED)
        if status == "unapproved":
            return err_reply(ERR_UNAPPROVED)
        if status is None:
            pub_policy = (
                self.trusted_publishers.get((sig_pub_id, sig_pubkey_sha))
                if has_valid_sig
                else None
            )
            if pub_policy is None:
                return err_reply(ERR_UNAPPROVED)
            self.tile_approvals.setdefault(s.canonical_digest, bool(pub_policy["allow_tiles"]))
            status = "approved"

        wasm_path = Path(self._tmpdir.name) / f"s{s.session_id}-g{s.session_gen}.wasm"
        wasm_path.write_bytes(wasm_bytes)
        s.wasm_path = wasm_path

        if status == "pending":
            s.state = "pending_approval"
            return err_reply(ERR_PENDING_APPROVAL)

        s.state = "opening"
        s.events.append(self._open_ready_event(s))
        return ok_reply(0, s.session_id, s.session_gen, 0)

    def _run_wasm_in_jsc(self, wasm_path: Path, app_op: int, req_bytes: bytes) -> tuple[str, bytes]:
        if not self.jsc_path.is_file():
            return ("error", bytes([ERR_INTERNAL]))
        req_hex = req_bytes.hex()
        js = f"""
const buf = readFile({str(wasm_path)!r}, "binary");
const mod = new WebAssembly.Module(buf);
if (WebAssembly.Module.imports(mod).length !== 0) throw new Error("IMPORTS");
const inst = new WebAssembly.Instance(mod, {{}});
const ex = inst.exports;
if (ex.sh_abi_version() !== {self._module_abi_int()}) throw new Error("BAD_ABI");
const reqHex = {req_hex!r};
const reqLen = reqHex.length / 2;
const reqPtr = reqLen > 0 ? ex.sh_alloc(reqLen) : 0;
if (reqLen > 0) {{
  const mem = new Uint8Array(ex.memory.buffer);
  for (let i = 0; i < reqLen; i++) {{
    mem[reqPtr + i] = parseInt(reqHex.substr(i * 2, 2), 16);
  }}
}}
const respCap = 65536;
const respPtr = ex.sh_alloc(respCap);
if (respPtr === 0) throw new Error("ALLOC_FAILED");
const rc = ex.sh_dispatch(1, {app_op}, reqPtr, reqLen, respPtr, respCap);
if (rc < 0) {{
  print("ERR:" + rc);
}} else {{
  const out = new Uint8Array(ex.memory.buffer, respPtr, rc);
  let hex = "";
  for (let i = 0; i < out.length; i++) hex += out[i].toString(16).padStart(2, "0");
  print("OK:" + hex);
}}
"""
        js_path = Path(self._tmpdir.name) / "run_job.js"
        js_path.write_text(js, encoding="utf-8")
        try:
            proc = subprocess.run(
                [str(self.jsc_path), str(js_path)],
                capture_output=True,
                text=True,
                timeout=self.jsc_timeout_s,
            )
        except subprocess.TimeoutExpired:
            return ("timeout", b"")
        if proc.returncode != 0:
            return ("trap", b"")
        line = proc.stdout.strip().splitlines()[-1] if proc.stdout.strip() else ""
        if line.startswith("OK:"):
            return ("ok", bytes.fromhex(line[3:]))
        if line.startswith("ERR:"):
            return ("error", bytes([ERR_MALFORMED]))
        return ("exited", b"")

    def _handle_submit(
        self,
        s: _SessionState,
        request_id: int,
        doc_handle: int,
        expected_rev: int,
        payload: bytes,
        mem: GuestMemory,
    ) -> tuple[int, int, int, int]:
        if self.approvals.get(s.canonical_digest) == "revoked":
            s.state = "closed"
            s.worker_alive = False
            return err_reply(ERR_REVOKED)
        if s.state == "opening":
            return err_reply(ERR_BUSY)
        if s.state != "ready" or not s.worker_alive:
            return err_reply(ERR_WORKER_EXITED)
        if len(payload) != 12:
            return err_reply(ERR_MALFORMED)
        if self._is_v03_plus() and expected_rev != 0:
            # Mirror HybridBroker::submit (doc_revs starts at 0 per doc_handle).
            cur_rev = s.doc_revs.get(doc_handle, 0)
            if expected_rev != cur_rev:
                return err_reply(ERR_STALE_REV, cur_rev)
        app_op, req_addr, req_len = struct.unpack(">III", payload)
        if req_len > MAX_CHUNK_BYTES:
            return err_reply(ERR_OVERFLOW)
        req_bytes = mem.read(req_addr, req_len) if req_len > 0 else b""
        if req_bytes is None:
            return err_reply(ERR_FORBIDDEN_MEM)
        assert s.wasm_path is not None

        kind, out = self._run_wasm_in_jsc(s.wasm_path, app_op, req_bytes)
        if kind == "ok":
            # Matches HybridBroker: 0.3 bumps doc_revs[doc_handle] on each successful reply.
            if self._is_v03_plus():
                reply_rev = s.doc_revs.get(doc_handle, 0) + 1
                s.doc_revs[doc_handle] = reply_rev
            else:
                reply_rev = expected_rev
            s.events.append((EVT_JOB_REPLY, request_id, reply_rev, len(out), out))
        elif kind == "trap":
            s.worker_alive = False
            s.events.append((EVT_JOB_ERROR, request_id, ERR_WORKER_TRAP, 0, b""))
        elif kind == "timeout":
            s.worker_alive = False
            s.events.append((EVT_JOB_ERROR, request_id, ERR_TIMEOUT, 0, b""))
        elif kind == "exited":
            s.worker_alive = False
            s.events.append((EVT_JOB_ERROR, request_id, ERR_WORKER_EXITED, 0, b""))
        else:
            code = out[0] if out else ERR_INTERNAL
            s.events.append((EVT_JOB_ERROR, request_id, code, 0, b""))
        return ok_reply(0, request_id, 0, 0)

    def _handle_poll(self, s: _SessionState, payload: bytes, mem: GuestMemory) -> tuple[int, int, int, int]:
        if len(payload) != 8:
            return err_reply(ERR_MALFORMED)
        out_addr, out_cap = struct.unpack(">II", payload)
        if out_cap > MAX_POLL_CAP:
            return err_reply(ERR_OVERFLOW)
        if not s.events:
            return err_reply(ERR_NO_DATA)
        evt_kind, d1, d2, d3, data = s.events[0]
        if data:
            if len(data) > out_cap:
                return err_reply(ERR_OVERFLOW)
            if not mem.write_checked(out_addr, data):
                return err_reply(ERR_FORBIDDEN_MEM)
        s.events.popleft()
        if evt_kind == EVT_OPEN_READY and s.state == "opening":
            s.state = "ready"
            s.worker_alive = True
        elif evt_kind == EVT_STREAM_CHUNK and self._is_v04_plus():
            st = s.streams.get(d1)
            if st is not None and st.direction == 1:
                st.delivered_bytes += len(data)
                if st.window_outstanding > 0:
                    st.window_outstanding -= 1
        return ok_reply(evt_kind, d1, d2, d3)

    def _run_stream_commit_in_jsc(
        self,
        wasm_path: Path,
        doc_handle: int,
        stream_kind: int,
        meta_bytes: bytes,
        data_bytes: bytes,
    ) -> tuple[str, bytes]:
        if not self.jsc_path.is_file():
            return ("error", bytes([ERR_INTERNAL]))
        meta_path = Path(self._tmpdir.name) / "stream_meta.bin"
        data_path = Path(self._tmpdir.name) / "stream_data.bin"
        meta_path.write_bytes(meta_bytes)
        data_path.write_bytes(data_bytes)
        js = f"""
const buf = readFile({str(wasm_path)!r}, "binary");
const metaBuf = new Uint8Array(readFile({str(meta_path)!r}, "binary"));
const dataBuf = new Uint8Array(readFile({str(data_path)!r}, "binary"));
const mod = new WebAssembly.Module(buf);
if (WebAssembly.Module.imports(mod).length !== 0) throw new Error("IMPORTS");
const inst = new WebAssembly.Instance(mod, {{}});
const ex = inst.exports;
if (ex.sh_abi_version() !== {self._module_abi_int()}) throw new Error("BAD_ABI");
const metaPtr = metaBuf.length > 0 ? ex.sh_alloc(metaBuf.length) : 0;
if (metaBuf.length > 0) {{
  if (metaPtr <= 0) throw new Error("META_ALLOC");
  new Uint8Array(ex.memory.buffer).set(metaBuf, metaPtr);
}}
const dataPtr = dataBuf.length > 0 ? ex.sh_alloc(dataBuf.length) : 0;
if (dataBuf.length > 0) {{
  if (dataPtr <= 0) throw new Error("DATA_ALLOC");
  new Uint8Array(ex.memory.buffer).set(dataBuf, dataPtr);
}}
const respCap = {MAX_STREAM_RESP_BYTES};
const respPtr = ex.sh_alloc(respCap);
if (respPtr <= 0) throw new Error("RESP_ALLOC");
const rc = ex.sh_stream_commit({doc_handle}, {stream_kind}, metaPtr, metaBuf.length, dataPtr, dataBuf.length, respPtr, respCap);
if (rc < 0 || rc > respCap) {{
  print("ERR:" + rc);
}} else {{
  const out = new Uint8Array(ex.memory.buffer, respPtr, rc);
  let hex = "";
  for (let i = 0; i < out.length; i++) hex += out[i].toString(16).padStart(2, "0");
  print("OK:" + hex);
}}
ex.sh_free(respPtr, respCap);
if (dataPtr > 0) ex.sh_free(dataPtr, dataBuf.length);
if (metaPtr > 0) ex.sh_free(metaPtr, metaBuf.length);
"""
        js_path = Path(self._tmpdir.name) / "run_stream_commit.js"
        js_path.write_text(js, encoding="utf-8")
        try:
            proc = subprocess.run(
                [str(self.jsc_path), str(js_path)],
                capture_output=True,
                text=True,
                timeout=self.jsc_timeout_s,
            )
        except subprocess.TimeoutExpired:
            return ("timeout", b"")
        if proc.returncode != 0:
            return ("trap", b"")
        line = proc.stdout.strip().splitlines()[-1] if proc.stdout.strip() else ""
        if line.startswith("OK:"):
            return ("ok", bytes.fromhex(line[3:]))
        if line.startswith("ERR:"):
            return ("error", bytes([ERR_INTERNAL]))
        return ("exited", b"")

    def _run_stream_export_in_jsc(
        self,
        wasm_path: Path,
        doc_handle: int,
        stream_kind: int,
        meta_bytes: bytes,
    ) -> tuple[str, bytes]:
        if not self.jsc_path.is_file():
            return ("error", bytes([ERR_INTERNAL]))
        meta_path = Path(self._tmpdir.name) / "export_meta.bin"
        meta_path.write_bytes(meta_bytes)
        js = f"""
const buf = readFile({str(wasm_path)!r}, "binary");
const metaBuf = new Uint8Array(readFile({str(meta_path)!r}, "binary"));
const mod = new WebAssembly.Module(buf);
if (WebAssembly.Module.imports(mod).length !== 0) throw new Error("IMPORTS");
const inst = new WebAssembly.Instance(mod, {{}});
const ex = inst.exports;
if (ex.sh_abi_version() !== {self._module_abi_int()}) throw new Error("BAD_ABI");
const metaPtr = metaBuf.length > 0 ? ex.sh_alloc(metaBuf.length) : 0;
if (metaBuf.length > 0) {{
  if (metaPtr <= 0) throw new Error("META_ALLOC");
  new Uint8Array(ex.memory.buffer).set(metaBuf, metaPtr);
}}
const lenPtr = ex.sh_alloc(4);
if (lenPtr <= 0) throw new Error("LEN_ALLOC");
new DataView(ex.memory.buffer).setUint32(lenPtr, 0, true);
const dataPtr = ex.sh_stream_export({doc_handle}, {stream_kind}, metaPtr, metaBuf.length, lenPtr);
if (dataPtr <= 0) {{
  print("ERR:" + dataPtr);
}} else {{
  const outLen = new DataView(ex.memory.buffer).getUint32(lenPtr, true);
  if (outLen > {self.max_upload_bytes} || dataPtr + outLen > ex.memory.buffer.byteLength) {{
    print("ERR:OOB");
  }} else {{
    const out = new Uint8Array(ex.memory.buffer, dataPtr, outLen);
    let hex = "";
    for (let i = 0; i < out.length; i++) hex += out[i].toString(16).padStart(2, "0");
    print("OK:" + hex);
    ex.sh_free(dataPtr, outLen);
  }}
}}
ex.sh_free(lenPtr, 4);
if (metaPtr > 0) ex.sh_free(metaPtr, metaBuf.length);
"""
        js_path = Path(self._tmpdir.name) / "run_stream_export.js"
        js_path.write_text(js, encoding="utf-8")
        try:
            proc = subprocess.run(
                [str(self.jsc_path), str(js_path)],
                capture_output=True,
                text=True,
                timeout=self.jsc_timeout_s,
            )
        except subprocess.TimeoutExpired:
            return ("timeout", b"")
        if proc.returncode != 0:
            return ("trap", b"")
        line = proc.stdout.strip().splitlines()[-1] if proc.stdout.strip() else ""
        if line.startswith("OK:"):
            return ("ok", bytes.fromhex(line[3:]))
        if line.startswith("ERR:"):
            return ("error", bytes([ERR_INTERNAL]))
        return ("exited", b"")

    def _pump_download_chunks(self, s: _SessionState, st: _StreamState, count: int) -> None:
        for _ in range(count):
            if st.download_offset >= len(st.expected_download):
                break
            chunk = st.expected_download[st.download_offset : st.download_offset + MAX_CHUNK_BYTES]
            seq = st.next_seq
            st.next_seq += 1
            st.download_offset += len(chunk)
            st.window_outstanding += 1
            s.events.append((EVT_STREAM_CHUNK, st.stream_id, seq, len(chunk), chunk))

    def _handle_stream_begin(
        self, s: _SessionState, flags: int, doc_handle: int, payload: bytes, mem: GuestMemory
    ) -> tuple[int, int, int, int]:
        if s.state != "ready" or len(payload) != 16:
            return err_reply(ERR_MALFORMED)
        stream_kind, total_bytes, meta_addr, meta_len = struct.unpack(">IIII", payload)
        if flags not in (0, 1):
            return err_reply(ERR_MALFORMED)
        if self._is_v04_plus() and meta_len > MAX_STREAM_META_BYTES:
            return err_reply(ERR_MALFORMED)
        meta_bytes = b""
        if meta_len > 0:
            raw_meta = mem.read(meta_addr, meta_len)
            if raw_meta is None:
                return err_reply(ERR_FORBIDDEN_MEM)
            meta_bytes = raw_meta

        if self._is_v04_plus():
            if flags == 1:
                if not (s.optional_features & FEAT_STREAMS):
                    return err_reply(ERR_UNAPPROVED)
                if total_bytes != 0:
                    return err_reply(ERR_MALFORMED)
                assert s.wasm_path is not None
                kind, data = self._run_stream_export_in_jsc(
                    s.wasm_path, doc_handle, stream_kind, meta_bytes
                )
                if kind != "ok":
                    code = data[0] if data else (ERR_TIMEOUT if kind == "timeout" else ERR_WORKER_TRAP)
                    return err_reply(code)
                if len(data) > self.max_upload_bytes:
                    return err_reply(ERR_QUOTA_EXCEEDED)
                sid = s.next_stream_id
                s.next_stream_id += 1
                st = _StreamState(
                    stream_id=sid,
                    direction=1,
                    stream_kind=stream_kind,
                    total_bytes=len(data),
                    doc_handle=doc_handle,
                    meta=meta_bytes,
                    expected_download=data,
                    download_sha256=hashlib.sha256(data).digest(),
                    credits_avail=STREAM_MAX_CREDITS,
                )
                s.streams[sid] = st
                # 0.4 contract: announce total_bytes via STREAM_CREDIT(d1=sid, d2=total_bytes, d3=0).
                s.events.append((EVT_STREAM_CREDIT, sid, len(data), 0, b""))
                self._pump_download_chunks(s, st, STREAM_MAX_CREDITS)
                return ok_reply(0, sid, STREAM_MAX_CREDITS, MAX_CHUNK_BYTES)

            # Upload (flags == 0) in 0.4.
            if total_bytes > self.max_upload_bytes:
                return err_reply(ERR_QUOTA_EXCEEDED)
            sid = s.next_stream_id
            s.next_stream_id += 1
            st = _StreamState(
                stream_id=sid,
                direction=0,
                stream_kind=stream_kind,
                total_bytes=total_bytes,
                doc_handle=doc_handle,
                meta=meta_bytes,
                credits_avail=STREAM_MAX_CREDITS,
            )
            s.streams[sid] = st
            return ok_reply(0, sid, STREAM_MAX_CREDITS, MAX_CHUNK_BYTES)

        if total_bytes > self.max_upload_bytes:
            return err_reply(ERR_QUOTA_EXCEEDED)
        sid = s.next_stream_id
        s.next_stream_id += 1
        st = _StreamState(
            stream_id=sid,
            direction=flags,
            stream_kind=stream_kind,
            total_bytes=total_bytes,
        )
        s.streams[sid] = st
        if flags == 0:
            # Credit-paced upload: grant initial 2 * 32 KiB window.
            grant = min(total_bytes, 2 * MAX_CHUNK_BYTES)
            st.credit_bytes = grant
            s.events.append((EVT_STREAM_CREDIT, sid, 0, grant, b""))
        return ok_reply(0, sid, MAX_CHUNK_BYTES, 0)

    def queue_download_data(self, session_id: int, stream_id: int, data: bytes) -> None:
        """Populate host-side download stream payload and enqueue credit-paced STREAM_CHUNK events."""
        s = self._sessions[session_id]
        st = s.streams[stream_id]
        if st.direction != 1 or len(data) != st.total_bytes:
            raise ValueError("Download data does not match stream configuration")
        st.expected_download = data
        off = 0
        seq = 0
        while off < len(data):
            chunk = data[off : off + MAX_CHUNK_BYTES]
            s.events.append((EVT_STREAM_CHUNK, stream_id, len(chunk), seq, chunk))
            off += len(chunk)
            seq += 1

    def _handle_stream_chunk(
        self, s: _SessionState, flags: int, payload: bytes, mem: GuestMemory
    ) -> tuple[int, int, int, int]:
        if len(payload) != 16:
            return err_reply(ERR_MALFORMED)
        stream_id, seq, guest_addr, chunk_len = struct.unpack(">IIII", payload)
        if flags not in (0, 1):
            return err_reply(ERR_MALFORMED)
        st = s.streams.get(stream_id)
        if st is None or st.cancelled:
            return err_reply(ERR_MALFORMED)

        if self._is_v04_plus() and flags == 1:
            # Download credit grant (buf_addr=0, chunk_len=0, grant in 1..4).
            if st.direction != 1:
                return err_reply(ERR_MALFORMED)
            grant_credits = seq
            if grant_credits < 1 or grant_credits > STREAM_MAX_CREDITS:
                return err_reply(ERR_MALFORMED)
            if guest_addr != 0 or chunk_len != 0:
                return err_reply(ERR_MALFORMED)
            if st.window_outstanding + grant_credits > STREAM_MAX_CREDITS:
                return err_reply(ERR_BUSY)
            self._pump_download_chunks(s, st, grant_credits)
            avail = max(0, STREAM_MAX_CREDITS - st.window_outstanding)
            return ok_reply(0, stream_id, avail, st.delivered_bytes)

        if st.direction != 0:
            return err_reply(ERR_MALFORMED)
        if seq != st.next_seq:
            return err_reply(ERR_MALFORMED)
        if chunk_len == 0 or chunk_len > MAX_CHUNK_BYTES:
            return err_reply(ERR_OVERFLOW)
        if self._is_v04_plus():
            if st.credits_avail == 0:
                return err_reply(ERR_BUSY)
            if len(st.received) + chunk_len > st.total_bytes:
                return err_reply(ERR_OVERFLOW)
            data = mem.read(guest_addr, chunk_len)
            if data is None:
                return err_reply(ERR_FORBIDDEN_MEM)
            st.received.extend(data)
            st.next_seq += 1
            return ok_reply(0, stream_id, st.credits_avail, len(st.received))

        if chunk_len > st.credit_bytes:
            return err_reply(ERR_OVERFLOW)
        if len(st.received) + chunk_len > st.total_bytes:
            return err_reply(ERR_OVERFLOW)
        data = mem.read(guest_addr, chunk_len)
        if data is None:
            return err_reply(ERR_FORBIDDEN_MEM)
        st.received.extend(data)
        st.credit_bytes -= chunk_len
        st.next_seq += 1
        rem = st.total_bytes - len(st.received)
        if rem > st.credit_bytes:
            grant = min(rem - st.credit_bytes, MAX_CHUNK_BYTES)
            st.credit_bytes += grant
            s.events.append((EVT_STREAM_CREDIT, stream_id, st.next_seq, grant, b""))
        return ok_reply(0, len(st.received), st.next_seq, 0)

    def _handle_stream_commit(
        self, s: _SessionState, flags: int, doc_handle: int, payload: bytes, mem: GuestMemory
    ) -> tuple[int, int, int, int]:
        if len(payload) != 8 or flags not in (0, 1):
            return err_reply(ERR_MALFORMED)
        stream_id, sha_addr = struct.unpack(">II", payload)
        st = s.streams.get(stream_id)
        if st is None or st.cancelled:
            return err_reply(ERR_MALFORMED)

        if self._is_v04_plus():
            if flags != st.direction:
                return err_reply(ERR_MALFORMED)
            want_sha: bytes | None = None
            if sha_addr != 0:
                want_sha = mem.read(sha_addr, 32)
                if want_sha is None:
                    return err_reply(ERR_FORBIDDEN_MEM)
            if st.direction == 1:
                if st.delivered_bytes != st.total_bytes:
                    return err_reply(ERR_MALFORMED)
                actual_sha = st.download_sha256
                if want_sha is not None and actual_sha != want_sha:
                    s.streams.pop(stream_id, None)
                    return err_reply(ERR_MALFORMED)
                s.streams.pop(stream_id, None)
                s.events.append((EVT_JOB_REPLY, stream_id, st.total_bytes, 32, actual_sha))
                return ok_reply(0, stream_id, st.total_bytes, 0)

            # Upload commit in 0.4.
            blob = bytes(st.received)
            if len(blob) != st.total_bytes:
                s.streams.pop(stream_id, None)
                return err_reply(ERR_MALFORMED)
            actual_sha = hashlib.sha256(blob).digest()
            if want_sha is not None and actual_sha != want_sha:
                s.streams.pop(stream_id, None)
                return err_reply(ERR_MALFORMED)
            s.streams.pop(stream_id, None)
            if s.optional_features & FEAT_STREAMS:
                assert s.wasm_path is not None
                eff_doc = doc_handle if doc_handle != 0 else st.doc_handle
                kind, resp = self._run_stream_commit_in_jsc(
                    s.wasm_path, eff_doc, st.stream_kind, st.meta, blob
                )
                if kind == "ok":
                    s.events.append((EVT_JOB_REPLY, stream_id, st.total_bytes, len(resp), resp))
                elif kind == "timeout":
                    s.events.append((EVT_JOB_ERROR, stream_id, ERR_TIMEOUT, 0, b""))
                elif kind == "trap":
                    s.events.append((EVT_JOB_ERROR, stream_id, ERR_WORKER_TRAP, 0, b""))
                else:
                    s.events.append((EVT_JOB_ERROR, stream_id, ERR_INTERNAL, 0, b""))
            else:
                s.events.append((EVT_JOB_REPLY, stream_id, st.total_bytes, 32, actual_sha))
            return ok_reply(0, stream_id, st.total_bytes, 0)

        want_sha = mem.read(sha_addr, 32)
        if want_sha is None:
            return err_reply(ERR_FORBIDDEN_MEM)
        blob = bytes(st.received) if st.direction == 0 else st.expected_download
        if len(blob) != st.total_bytes:
            return err_reply(ERR_MALFORMED)
        if hashlib.sha256(blob).digest() != want_sha:
            return err_reply(ERR_MALFORMED)
        s.streams.pop(stream_id, None)
        return ok_reply(0, stream_id, len(blob), 0)

    def _run_render_tile_in_jsc(
        self, wasm_path: Path, x: int, y: int, w: int, h: int
    ) -> tuple[str, bytes]:
        if not self.jsc_path.is_file():
            return ("error", bytes([ERR_INTERNAL]))
        needed = w * h * 4
        js = f"""
const buf = readFile({str(wasm_path)!r}, "binary");
const mod = new WebAssembly.Module(buf);
if (WebAssembly.Module.imports(mod).length !== 0) throw new Error("IMPORTS");
const inst = new WebAssembly.Instance(mod, {{}});
const ex = inst.exports;
if (ex.sh_abi_version() !== {self._module_abi_int()}) throw new Error("BAD_ABI");
if (typeof ex.sh_render_tile !== "function") {{
  print("ERR:NO_TILE");
}} else {{
  const outPtr = ex.sh_alloc({needed});
  if (outPtr === 0) throw new Error("ALLOC_FAILED");
  const rc = ex.sh_render_tile(1, {x}, {y}, {w}, {h}, outPtr, {needed});
  if (rc < 0 || rc > {needed}) {{
    print("ERR:" + rc);
  }} else {{
    const out = new Uint8Array(ex.memory.buffer, outPtr, rc);
    let hex = "";
    for (let i = 0; i < out.length; i++) hex += out[i].toString(16).padStart(2, "0");
    print("OK:" + hex);
  }}
}}
"""
        js_path = Path(self._tmpdir.name) / "run_tile.js"
        js_path.write_text(js, encoding="utf-8")
        try:
            proc = subprocess.run(
                [str(self.jsc_path), str(js_path)],
                capture_output=True,
                text=True,
                timeout=self.jsc_timeout_s,
            )
        except subprocess.TimeoutExpired:
            return ("timeout", b"")
        if proc.returncode != 0:
            return ("trap", b"")
        line = proc.stdout.strip().splitlines()[-1] if proc.stdout.strip() else ""
        if line.startswith("OK:"):
            return ("ok", bytes.fromhex(line[3:]))
        if line == "ERR:NO_TILE":
            return ("error", bytes([ERR_UNAPPROVED]))
        if line.startswith("ERR:"):
            return ("error", bytes([ERR_MALFORMED]))
        return ("exited", b"")

    def _emit_tiles(self, s: _SessionState, vp: _ViewportState) -> None:
        while len(vp.inflight) < vp.max_inflight:
            seq = vp.next_tile_seq
            vp.next_tile_seq += 1
            vp.inflight.add(seq)
            tile_hdr = struct.pack(">IIII", vp.viewport_gen, seq, vp.tile_size, vp.tile_size)
            if self._is_v03_plus():
                s.events.append((EVT_TILE_FRAME, vp.viewport_gen, seq, len(tile_hdr), tile_hdr))
            else:
                s.events.append((EVT_TILE_FRAME, seq, len(tile_hdr), vp.viewport_gen, tile_hdr))

    def _handle_viewport_open(self, s: _SessionState, payload: bytes) -> tuple[int, int, int, int]:
        if not self._tiles_allowed(s):
            return err_reply(ERR_UNAPPROVED)
        if s.state != "ready" or len(payload) != 8:
            return err_reply(ERR_MALFORMED)
        width, height, tile_size, max_inflight = struct.unpack(">HHHH", payload)
        if width == 0 or height == 0 or tile_size != 256 or not (1 <= max_inflight <= 2):
            return err_reply(ERR_MALFORMED)
        vgen = s.next_viewport_gen
        s.next_viewport_gen += 1
        vp = _ViewportState(
            viewport_gen=vgen,
            width=width,
            height=height,
            tile_size=tile_size,
            max_inflight=max_inflight,
        )
        s.viewport = vp
        self._emit_tiles(s, vp)
        return ok_reply(0, vgen, max_inflight, 0)

    def _handle_render_tile(
        self,
        s: _SessionState,
        flags: int,
        viewport_gen: int,
        request_id: int,
        payload: bytes,
    ) -> tuple[int, int, int, int]:
        if not self._is_v03_plus():
            return err_reply(ERR_MALFORMED)
        if self.approvals.get(s.canonical_digest) == "revoked":
            s.state = "closed"
            s.worker_alive = False
            return err_reply(ERR_REVOKED)
        if s.state == "opening":
            return err_reply(ERR_BUSY)
        if s.state != "ready" or not s.worker_alive:
            return err_reply(ERR_WORKER_EXITED)
        if not self._tiles_allowed(s):
            return err_reply(ERR_UNAPPROVED)
        if flags != 0 or len(payload) != 12:
            return err_reply(ERR_MALFORMED)
        if s.viewport is None or s.viewport.viewport_gen == 0 or viewport_gen != s.viewport.viewport_gen:
            return err_reply(ERR_STALE_SESSION)
        x, y, w, h = struct.unpack(">iiHH", payload)
        if w == 0 or h == 0 or w > 256 or h > 256:
            return err_reply(ERR_MALFORMED)
        assert s.wasm_path is not None

        kind, out = self._run_render_tile_in_jsc(s.wasm_path, x, y, w, h)
        if kind == "ok":
            seq = s.next_render_tile_seq
            s.next_render_tile_seq += 1
            # 0.3 TILE_FRAME: D1=viewport_gen, D2=tile_seq, D3=byte_len.
            s.events.append((EVT_TILE_FRAME, viewport_gen, seq, len(out), out))
        elif kind == "trap":
            s.worker_alive = False
            s.events.append((EVT_JOB_ERROR, request_id, ERR_WORKER_TRAP, 0, b""))
        elif kind == "timeout":
            s.worker_alive = False
            s.events.append((EVT_JOB_ERROR, request_id, ERR_TIMEOUT, 0, b""))
        elif kind == "exited":
            s.worker_alive = False
            s.events.append((EVT_JOB_ERROR, request_id, ERR_WORKER_EXITED, 0, b""))
        else:
            code = out[0] if out else ERR_INTERNAL
            s.events.append((EVT_JOB_ERROR, request_id, code, 0, b""))
        return ok_reply(0, request_id, viewport_gen, 0)

    def _handle_tile_ack(self, s: _SessionState, payload: bytes) -> tuple[int, int, int, int]:
        if len(payload) != 8 or s.viewport is None:
            return err_reply(ERR_MALFORMED)
        vgen, tile_seq = struct.unpack(">II", payload)
        vp = s.viewport
        if vgen != vp.viewport_gen or tile_seq not in vp.inflight:
            return err_reply(ERR_MALFORMED)
        vp.inflight.remove(tile_seq)
        vp.acked.append(tile_seq)
        self._emit_tiles(s, vp)
        return ok_reply(0, vgen, len(vp.inflight), 0)

    def _handle_cancel(self, s: _SessionState, payload: bytes) -> tuple[int, int, int, int]:
        if len(payload) != 4:
            return err_reply(ERR_MALFORMED)
        (target_id,) = struct.unpack(">I", payload)
        s.cancelled_reqs.add(target_id)
        found = 0
        # Purge active stream state and unpolled stream events on CANCEL in 0.4 only.
        # In 0.2/0.3, CANCEL targets request_id namespace only so stream_id=1 does not collide.
        if self._is_v04_plus():
            if target_id in s.streams:
                s.streams.pop(target_id, None)
                found = 1
            kept_s = deque(
                e for e in s.events
                if not (e[0] in (EVT_STREAM_CHUNK, EVT_STREAM_CREDIT) and e[1] == target_id)
            )
            if len(kept_s) != len(s.events):
                s.events = kept_s
                found = 1
        # Remove queued JOB_REPLY for target request_id and enqueue JOB_ERROR CANCELLED.
        kept = deque(e for e in s.events if not (e[0] == EVT_JOB_REPLY and e[1] == target_id))
        if len(kept) != len(s.events):
            s.events = kept
            s.events.append((EVT_JOB_ERROR, target_id, ERR_CANCELLED, 0, b""))
            found = 1
        return ok_reply(0, target_id, found, 0)

    def _run_render_surface_in_jsc(
        self, wasm_path: Path, doc_handle: int, w: int, h: int, arg0: int, arg1: int, ts_ms: int
    ) -> tuple[str, bytes]:
        if not self.jsc_path.is_file():
            return ("error", bytes([ERR_INTERNAL]))
        needed = w * h * 4
        js = f"""
const buf = readFile({str(wasm_path)!r}, "binary");
const mod = new WebAssembly.Module(buf);
if (WebAssembly.Module.imports(mod).length !== 0) throw new Error("IMPORTS");
const inst = new WebAssembly.Instance(mod, {{}});
const ex = inst.exports;
const abi = ex.sh_abi_version();
if (abi !== {MODULE_ABI_V10} && abi !== {MODULE_ABI_V11}) throw new Error("BAD_ABI");
if (typeof ex.sh_render_surface !== "function") {{
  print("ERR:NO_SURFACE");
}} else {{
  const ptr = ex.sh_render_surface({doc_handle}, {w}, {h}, {arg0}, {arg1}, {ts_ms});
  if (ptr <= 0 || ptr + {needed} > ex.memory.buffer.byteLength) {{
    print("ERR:" + ptr);
  }} else {{
    const out = new Uint8Array(ex.memory.buffer, ptr, {needed});
    let hex = "";
    for (let i = 0; i < out.length; i++) hex += out[i].toString(16).padStart(2, "0");
    print("OK:" + hex);
  }}
}}
"""
        js_path = Path(self._tmpdir.name) / "run_surface.js"
        js_path.write_text(js, encoding="utf-8")
        try:
            proc = subprocess.run(
                [str(self.jsc_path), str(js_path)],
                capture_output=True,
                text=True,
                timeout=self.jsc_timeout_s,
            )
        except subprocess.TimeoutExpired:
            return ("timeout", b"")
        if proc.returncode != 0:
            return ("trap", b"")
        line = proc.stdout.strip().splitlines()[-1] if proc.stdout.strip() else ""
        if line.startswith("OK:"):
            return ("ok", bytes.fromhex(line[3:]))
        if line == "ERR:NO_SURFACE":
            return ("error", bytes([ERR_UNAPPROVED]))
        if line.startswith("ERR:"):
            return ("error", bytes([ERR_MALFORMED]))
        return ("exited", b"")

    def _set_diag(self, s: _SessionState | None, code: int, msg: str) -> None:
        self._last_diag_code = code
        self._last_diag_msg = msg[:MAX_DIAG_ERR_BYTES]
        if s is not None:
            s.last_diag_code = code
            s.last_diag_msg = msg[:MAX_DIAG_ERR_BYTES]

    def _handle_surface_open(self, s: _SessionState, payload: bytes) -> tuple[int, int, int, int]:
        if s.state != "ready" or len(payload) != 8:
            self._set_diag(s, ERR_MALFORMED, "SURFACE_OPEN requires ready session and 8-byte payload")
            return err_reply(ERR_MALFORMED)
        width, height = struct.unpack(">II", payload)
        if width == 0 or height == 0 or width > 4096 or height > 4096:
            self._set_diag(s, ERR_MALFORMED, "Invalid surface dimensions")
            return err_reply(ERR_MALFORMED)
        sgen = s.next_surface_gen
        s.next_surface_gen += 1
        s.surface = _SurfaceState(surface_gen=sgen, width=width, height=height)
        return ok_reply(0, sgen, width, height)

    def _handle_surface_render(
        self, s: _SessionState, surface_gen: int, request_id: int, doc_handle: int, payload: bytes
    ) -> tuple[int, int, int, int]:
        if s.state != "ready" or not s.worker_alive:
            self._set_diag(s, ERR_WORKER_EXITED, "Worker not alive")
            return err_reply(ERR_WORKER_EXITED)
        if len(payload) != 12 or s.surface is None or surface_gen != s.surface.surface_gen:
            self._set_diag(s, ERR_STALE_SESSION, "Stale or missing surface_gen")
            return err_reply(ERR_STALE_SESSION)
        arg0, arg1, ts_ms = struct.unpack(">iii", payload)
        assert s.wasm_path is not None
        kind, out = self._run_render_surface_in_jsc(
            s.wasm_path, doc_handle, s.surface.width, s.surface.height, arg0, arg1, ts_ms
        )
        if kind == "ok":
            s.surface.pixels = out
            s.surface.seq += 1
            return ok_reply(0, request_id, s.surface.surface_gen, 0)
        code = out[0] if (kind == "error" and out) else (ERR_TIMEOUT if kind == "timeout" else ERR_WORKER_TRAP)
        self._set_diag(s, code, f"sh_render_surface failed: {kind}")
        return err_reply(code)

    def _handle_surface_acquire(
        self, s: _SessionState, surface_gen: int, payload: bytes, mem: GuestMemory
    ) -> tuple[int, int, int, int]:
        if len(payload) != 16 or s.surface is None or surface_gen != s.surface.surface_gen:
            self._set_diag(s, ERR_STALE_SESSION, "Stale or missing surface_gen on acquire")
            return err_reply(ERR_STALE_SESSION)
        dst_addr, dst_rowbytes, packed_wh, last_seq = struct.unpack(">IIII", payload)
        w = (packed_wh >> 16) & 0xFFFF
        h = packed_wh & 0xFFFF
        surf = s.surface
        if w != surf.width or h != surf.height or dst_rowbytes < w * 4:
            self._set_diag(s, ERR_MALFORMED, "Surface acquire dimensions or rowbytes mismatch")
            return err_reply(ERR_MALFORMED)
        if surf.seq == 0 or surf.seq == last_seq:
            return ok_reply(0, surf.seq, packed_wh, 0)
        row_bytes = w * 4
        if len(surf.pixels) != row_bytes * h:
            self._set_diag(s, ERR_INTERNAL, "Surface buffer size mismatch")
            return err_reply(ERR_INTERNAL)
        for y in range(h):
            row = surf.pixels[y * row_bytes : (y + 1) * row_bytes]
            if not mem.write_checked(dst_addr + y * dst_rowbytes, row):
                self._set_diag(s, ERR_FORBIDDEN_MEM, "Surface acquire destination out of bounds")
                return err_reply(ERR_FORBIDDEN_MEM)
        return ok_reply(0, surf.seq, packed_wh, 1)

    def _handle_get_last_error(
        self, s: _SessionState | None, payload: bytes, mem: GuestMemory
    ) -> tuple[int, int, int, int]:
        if len(payload) != 8:
            return err_reply(ERR_MALFORMED)
        out_addr, out_cap = struct.unpack(">II", payload)
        if out_cap > MAX_DIAG_ERR_BYTES:
            return err_reply(ERR_OVERFLOW)
        code = s.last_diag_code if s is not None else self._last_diag_code
        msg = s.last_diag_msg if s is not None else self._last_diag_msg
        raw = msg.encode("utf-8")[:out_cap]
        if raw and not mem.write_checked(out_addr, raw):
            return err_reply(ERR_FORBIDDEN_MEM)
        return ok_reply(0, len(raw), code, 0)

    def _handle_close(self, s: _SessionState, payload: bytes) -> tuple[int, int, int, int]:
        if len(payload) != 0:
            return err_reply(ERR_MALFORMED)
        s.state = "closed"
        s.worker_alive = False
        s.events.append(self._session_closed_event(s, 0))
        self._sessions.pop(s.session_id, None)
        return ok_reply(0, s.session_id, s.session_gen, 0)
