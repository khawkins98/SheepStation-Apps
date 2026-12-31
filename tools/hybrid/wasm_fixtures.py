"""Deterministic pure-Python builder for valid zero-import Wasm ABI 0.2/0.3 fixtures."""
from __future__ import annotations

import hashlib
import struct

WASM_MAGIC_VERSION = b"\x00asm\x01\x00\x00\x00"
I32 = 0x7F
VOID = 0x40
FUNCTYPE = 0x60

# Module ABI versions returned by sh_abi_version().
ABI_VERSION_V02 = 0x00000002
ABI_VERSION_V03 = 0x00000003
ABI_VERSION_V04 = 0x00000004
ABI_VERSION_V10 = 0x00010000

# FNV-1a 32-bit constants (computed big-endian in resp[0..4)).
FNV1A_OFFSET = 0x811C9DC5
FNV1A_PRIME = 0x01000193


def fnv1a32(data: bytes) -> int:
    """Compute standard 32-bit FNV-1a hash matching the echo Wasm fixture."""
    h = FNV1A_OFFSET
    for b in data:
        h = ((h ^ b) * FNV1A_PRIME) & 0xFFFFFFFF
    return h


def _uleb128(value: int) -> bytes:
    if value < 0:
        raise ValueError("ULEB128 requires non-negative integer")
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


def _sleb128(value: int) -> bytes:
    out = bytearray()
    while True:
        byte = value & 0x7F
        value >>= 7
        if (value == 0 and (byte & 0x40) == 0) or (value == -1 and (byte & 0x40) != 0):
            out.append(byte)
            break
        out.append(byte | 0x80)
    return bytes(out)


def _s32(value: int) -> bytes:
    """Encode an i32.const literal (accepting signed or unsigned 32-bit value)."""
    v = value & 0xFFFFFFFF
    if v >= 0x80000000:
        v -= 0x100000000
    return bytes([0x41]) + _sleb128(v)


def _vec(items: list[bytes]) -> bytes:
    return _uleb128(len(items)) + b"".join(items)


def _name(text: str) -> bytes:
    raw = text.encode("utf-8")
    return _uleb128(len(raw)) + raw


def _section(sec_id: int, payload: bytes) -> bytes:
    return bytes([sec_id]) + _uleb128(len(payload)) + payload


def _func_body(local_decls: list[tuple[int, int]], code: bytes) -> bytes:
    locals_vec = _vec([_uleb128(count) + bytes([vtype]) for count, vtype in local_decls])
    body = locals_vec + code + b"\x0b"
    return _uleb128(len(body)) + body


def _local_get(idx: int) -> bytes:
    return b"\x20" + _uleb128(idx)


def _local_set(idx: int) -> bytes:
    return b"\x21" + _uleb128(idx)


def _global_get(idx: int) -> bytes:
    return b"\x23" + _uleb128(idx)


def _global_set(idx: int) -> bytes:
    return b"\x24" + _uleb128(idx)


def _i32_load8_u(offset: int = 0) -> bytes:
    return b"\x2d\x00" + _uleb128(offset)


def _i32_store8(offset: int = 0) -> bytes:
    return b"\x3a\x00" + _uleb128(offset)


def _build_core_module(
    mode: str,
    *,
    max_pages: int = 16,
    abi_version: int = ABI_VERSION_V03,
) -> bytes:
    """Emit the minimal valid zero-import Wasm ABI 0.2/0.3 module for mode in {echo, trap, timeout}."""
    if mode not in ("echo", "trap", "timeout"):
        raise ValueError(f"Unsupported fixture mode: {mode!r}")

    # Types:
    #   0: () -> (i32)                         sh_abi_version
    #   1: (i32) -> (i32)                      sh_alloc, sh_close
    #   2: (i32, i32) -> ()                    sh_free
    #   3: (i32, i32, i32, i32, i32, i32) -> (i32) sh_dispatch
    type_sec = _section(
        1,
        _vec([
            bytes([FUNCTYPE]) + _vec([]) + _vec([bytes([I32])]),
            bytes([FUNCTYPE]) + _vec([bytes([I32])]) + _vec([bytes([I32])]),
            bytes([FUNCTYPE]) + _vec([bytes([I32]), bytes([I32])]) + _vec([]),
            bytes([FUNCTYPE]) + _vec([bytes([I32])] * 6) + _vec([bytes([I32])]),
        ]),
    )

    # Functions: 0=sh_abi_version, 1=sh_alloc, 2=sh_free, 3=sh_dispatch, 4=sh_close
    func_sec = _section(3, _vec([b"\x00", b"\x01", b"\x02", b"\x03", b"\x01"]))

    # Memory 0: initial=4 pages (256 KiB), explicit max=max_pages (default 16 = 1 MiB)
    # Sized so sh_alloc(16) + sh_alloc(65536) succeeds with headroom for the real host broker.
    mem_sec = _section(
        5,
        _vec([b"\x01" + _uleb128(4) + _uleb128(max_pages)]),
    )

    # Globals:
    #   0: mut i32 bump     = 64
    #   1: mut i32 last_ptr = 0
    #   2: mut i32 last_len = 0
    global_sec = _section(
        6,
        _vec([
            bytes([I32, 0x01]) + _s32(64) + b"\x0b",
            bytes([I32, 0x01]) + _s32(0) + b"\x0b",
            bytes([I32, 0x01]) + _s32(0) + b"\x0b",
        ]),
    )

    # Exact 6 required exports (no optional sh_render_tile for Stage 1 probe fixtures).
    export_sec = _section(
        7,
        _vec([
            _name("memory") + b"\x02" + _uleb128(0),
            _name("sh_abi_version") + b"\x00" + _uleb128(0),
            _name("sh_alloc") + b"\x00" + _uleb128(1),
            _name("sh_free") + b"\x00" + _uleb128(2),
            _name("sh_dispatch") + b"\x00" + _uleb128(3),
            _name("sh_close") + b"\x00" + _uleb128(4),
        ]),
    )

    # func 0: sh_abi_version() -> abi_version (default 0x00000003)
    body_abi = _func_body([], _s32(abi_version))

    # func 1: sh_alloc(len: i32) -> i32
    # locals: 0=len, 1=aligned, 2=ptr, 3=new_end, 4=mem_bytes
    code_alloc = b"".join([
        # if (len <= 0) return 0
        _local_get(0), _s32(0), b"\x4c",  # i32.le_s
        b"\x04", bytes([VOID]),
        _s32(0), b"\x0f",  # return 0
        b"\x0b",
        # aligned = (len + 7) & ~7
        _local_get(0), _s32(7), b"\x6a", _s32(-8), b"\x71", _local_set(1),
        # if (aligned < len) return 0  (overflow guard)
        _local_get(1), _local_get(0), b"\x49",  # i32.lt_u
        b"\x04", bytes([VOID]),
        _s32(0), b"\x0f",
        b"\x0b",
        # ptr = bump
        _global_get(0), _local_set(2),
        # new_end = ptr + aligned
        _local_get(2), _local_get(1), b"\x6a", _local_set(3),
        # mem_bytes = memory.size(0) << 16
        b"\x3f\x00", _s32(16), b"\x74", _local_set(4),
        # if (new_end < ptr || new_end > mem_bytes) return 0
        _local_get(3), _local_get(2), b"\x49",  # i32.lt_u
        _local_get(3), _local_get(4), b"\x4b",  # i32.gt_u
        b"\x72",  # i32.or
        b"\x04", bytes([VOID]),
        _s32(0), b"\x0f",
        b"\x0b",
        # bump = new_end; last_ptr = ptr; last_len = aligned; return ptr
        _local_get(3), _global_set(0),
        _local_get(2), _global_set(1),
        _local_get(1), _global_set(2),
        _local_get(2),
    ])
    body_alloc = _func_body([(4, I32)], code_alloc)

    # func 2: sh_free(ptr: i32, len: i32) -> ()
    # LIFO free: if ptr != 0 && ptr == last_ptr && ((len + 7) & ~7) == last_len: reclaim.
    code_free = b"".join([
        _local_get(0), _s32(0), b"\x47",  # ptr != 0
        _local_get(0), _global_get(1), b"\x46",  # ptr == last_ptr
        b"\x71",
        _local_get(1), _s32(7), b"\x6a", _s32(-8), b"\x71",
        _global_get(2), b"\x46",
        b"\x71",
        b"\x04", bytes([VOID]),
        _local_get(0), _global_set(0),
        _s32(0), _global_set(1),
        _s32(0), _global_set(2),
        b"\x0b",
    ])
    body_free = _func_body([], code_free)

    # func 3: sh_dispatch(handle, op, req_ptr, req_len, resp_ptr, resp_cap) -> i32
    if mode == "trap":
        body_dispatch = _func_body([], b"\x00" + _s32(0))  # unreachable
    elif mode == "timeout":
        body_dispatch = _func_body(
            [],
            b"\x03" + bytes([VOID]) + b"\x0c\x00" + b"\x0b" + _s32(0),  # loop { br 0 }
        )
    else:
        # echo: computes FNV-1a 32-bit checksum of req[0..req_len), stores BE u32 at resp_ptr.
        # params: 0=handle, 1=op, 2=req_ptr, 3=req_len, 4=resp_ptr, 5=resp_cap
        # locals: 6=i, 7=hash, 8=mem_bytes
        code_echo = b"".join([
            # mem_bytes = memory.size(0) << 16
            b"\x3f\x00", _s32(16), b"\x74", _local_set(8),
            # if (req_len < 0 || resp_cap < 4 || resp_ptr <= 0) return -3
            _local_get(3), _s32(0), b"\x48",  # req_len < 0
            _local_get(5), _s32(4), b"\x48",  # resp_cap < 4
            b"\x72",
            _local_get(4), _s32(0), b"\x4c",  # resp_ptr <= 0
            b"\x72",
            b"\x04", bytes([VOID]),
            _s32(-3), b"\x0f",
            b"\x0b",
            # if (resp_ptr > mem_bytes || (mem_bytes - resp_ptr) < 4) return -3
            _local_get(4), _local_get(8), b"\x4b",  # i32.gt_u
            _local_get(8), _local_get(4), b"\x6b", _s32(4), b"\x49",  # i32.lt_u
            b"\x72",
            b"\x04", bytes([VOID]),
            _s32(-3), b"\x0f",
            b"\x0b",
            # if (req_len > 0 && (req_ptr <= 0 || req_ptr > mem_bytes || (mem_bytes - req_ptr) < req_len)) return -3
            _local_get(3), _s32(0), b"\x4a",  # i32.gt_s
            b"\x04", bytes([VOID]),
            _local_get(2), _s32(0), b"\x4c",
            _local_get(2), _local_get(8), b"\x4b",
            b"\x72",
            _local_get(8), _local_get(2), b"\x6b", _local_get(3), b"\x49",
            b"\x72",
            b"\x04", bytes([VOID]),
            _s32(-3), b"\x0f",
            b"\x0b",
            b"\x0b",
            # if (op != 1) return -2
            _local_get(1), _s32(1), b"\x47",
            b"\x04", bytes([VOID]),
            _s32(-2), b"\x0f",
            b"\x0b",
            # hash = 0x811c9dc5; i = 0
            _s32(FNV1A_OFFSET), _local_set(7),
            _s32(0), _local_set(6),
            # block { loop { br_if 1 (i >=u req_len); hash = (hash ^ load8_u(req_ptr+i)) * FNV1A_PRIME; i++; br 0 } }
            b"\x02", bytes([VOID]),
            b"\x03", bytes([VOID]),
            _local_get(6), _local_get(3), b"\x4f", b"\x0d\x01",  # i >=u req_len -> break
            _local_get(7),
            _local_get(2), _local_get(6), b"\x6a", _i32_load8_u(0),
            b"\x73",  # i32.xor
            _s32(FNV1A_PRIME), b"\x6c",  # i32.mul
            _local_set(7),
            _local_get(6), _s32(1), b"\x6a", _local_set(6),
            b"\x0c\x00",  # continue
            b"\x0b",
            b"\x0b",
            # store big-endian u32 hash at resp_ptr[0..4)
            _local_get(4), _local_get(7), _s32(24), b"\x76", _i32_store8(0),
            _local_get(4), _local_get(7), _s32(16), b"\x76", _i32_store8(1),
            _local_get(4), _local_get(7), _s32(8), b"\x76", _i32_store8(2),
            _local_get(4), _local_get(7), _i32_store8(3),
            _s32(4),
        ])
        body_dispatch = _func_body([(3, I32)], code_echo)

    # func 4: sh_close(handle: i32) -> i32 (resets bump allocator)
    code_close = b"".join([
        _s32(64), _global_set(0),
        _s32(0), _global_set(1),
        _s32(0), _global_set(2),
        _s32(0),
    ])
    body_close = _func_body([], code_close)

    code_sec = _section(10, _vec([body_abi, body_alloc, body_free, body_dispatch, body_close]))

    return WASM_MAGIC_VERSION + type_sec + func_sec + mem_sec + global_sec + export_sec + code_sec


def _pad_with_custom_section(wasm_core: bytes, target_size: int, *, seed: int = 0) -> bytes:
    """Pad a valid Wasm module to exact target_size bytes using a valid custom section."""
    if target_size < len(wasm_core):
        raise ValueError(f"target_size {target_size} < core module size {len(wasm_core)}")
    if target_size == len(wasm_core):
        return wasm_core

    sec_name = b"hybrid-s1-pad"
    name_part = _uleb128(len(sec_name)) + sec_name
    overhead_base = len(wasm_core) + 1 + len(name_part)

    # Solve fixed point for LEB128(sec_len) width (1..5 bytes).
    leb_width = 1
    while True:
        sec_len = target_size - len(wasm_core) - 1 - leb_width
        new_width = len(_uleb128(sec_len))
        if new_width == leb_width:
            break
        leb_width = new_width

    fill_len = target_size - (overhead_base + leb_width)
    if fill_len < 0:
        raise ValueError(
            f"target_size {target_size} leaves insufficient room for custom section header "
            f"(need at least {overhead_base + leb_width} bytes)"
        )

    header = wasm_core + b"\x00" + _uleb128(sec_len) + name_part
    # Fast deterministic 64 KiB tile stamped per chunk so 128 MiB builds in <0.2s.
    tile_buf = bytearray()
    block_idx = 0
    while len(tile_buf) < 65536:
        tile_buf += hashlib.sha256(
            f"hybrid-s1-wasm:{target_size}:{seed}:{block_idx}".encode("ascii")
        ).digest()
        block_idx += 1
    tile = bytes(tile_buf[:65536])

    out = bytearray(target_size)
    out[: len(header)] = header
    pos = len(header)
    chunk_num = 0
    while pos < target_size:
        take = min(len(tile), target_size - pos)
        if chunk_num == 0:
            out[pos : pos + take] = tile[:take]
        else:
            stamped = bytearray(tile[:take])
            stamp = struct.pack(">Q", chunk_num)
            for k in range(min(8, take)):
                stamped[k] ^= stamp[k]
            out[pos : pos + take] = stamped
        pos += take
        chunk_num += 1
    assert len(out) == target_size
    return bytes(out)


def build_fixture_wasm(kind: str, *, abi_version: int = ABI_VERSION_V10) -> bytes:
    """Build one of the four pinned valid Wasm ABI 0.2/0.3 modules.

    Supported kinds:
      - "echo_64k":    exact 65,536-byte module computing FNV-1a 32-bit BE checksum on op=1
      - "stress_128m": exact 134,217,728-byte module computing FNV-1a 32-bit BE checksum on op=1
      - "trap_64k":    exact 65,536-byte module executing `unreachable` on sh_dispatch
      - "timeout_64k": exact 65,536-byte module looping forever on sh_dispatch
    """
    if kind == "echo_64k":
        return _pad_with_custom_section(
            _build_core_module("echo", abi_version=abi_version), 64 * 1024, seed=1
        )
    if kind == "stress_128m":
        return _pad_with_custom_section(
            _build_core_module("echo", abi_version=abi_version), 128 * 1024 * 1024, seed=2
        )
    if kind == "trap_64k":
        return _pad_with_custom_section(
            _build_core_module("trap", abi_version=abi_version), 64 * 1024, seed=3
        )
    if kind == "timeout_64k":
        return _pad_with_custom_section(
            _build_core_module("timeout", abi_version=abi_version), 64 * 1024, seed=4
        )
    raise ValueError(f"Unknown Stage 1 Wasm fixture kind: {kind!r}")
