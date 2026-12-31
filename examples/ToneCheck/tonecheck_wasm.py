"""Deterministic pure-Python Wasm ABI 1.0 builder for ToneCheck v1 and v2."""
from __future__ import annotations

import argparse
import hashlib
import json
from pathlib import Path
import struct
import subprocess

WASM_MAGIC_VERSION = b"\x00asm\x01\x00\x00\x00"
I32 = 0x7F
VOID = 0x40
FUNCTYPE = 0x60

# Module ABI 1.0 constants.
ABI_VERSION_V10 = 0x00010000
ABI_VERSION = ABI_VERSION_V10
MEM_INITIAL_PAGES = 8   # 512 KiB
MEM_MAX_PAGES = 16      # 1 MiB
HEAP_BASE = 64
DEFAULT_TONE_LEVEL = 2
MAX_TONE_LEVEL = 4

# FNV-1a 32-bit constants.
FNV1A_OFFSET = 0x811C9DC5
FNV1A_PRIME = 0x01000193

DEFAULT_JSC_PATH = Path("/System/Library/Frameworks/JavaScriptCore.framework/Versions/A/Helpers/jsc")
VARIANTS = ("v1", "v2")


def fnv1a32(data: bytes) -> int:
    """Compute standard 32-bit FNV-1a hash."""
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


def _lget(idx: int) -> bytes:
    return b"\x20" + _uleb128(idx)


def _lset(idx: int) -> bytes:
    return b"\x21" + _uleb128(idx)


def _gget(idx: int) -> bytes:
    return b"\x23" + _uleb128(idx)


def _gset(idx: int) -> bytes:
    return b"\x24" + _uleb128(idx)


def _call(idx: int) -> bytes:
    return b"\x10" + _uleb128(idx)


def _i32_load8_u(offset: int = 0) -> bytes:
    return b"\x2d\x00" + _uleb128(offset)


def _i32_store8(offset: int = 0) -> bytes:
    return b"\x3a\x00" + _uleb128(offset)


def _i32_store(offset: int = 0) -> bytes:
    return b"\x36\x02" + _uleb128(offset)


# Wasm opcode shortcuts.
OP_BLOCK = b"\x02\x40"
OP_LOOP = b"\x03\x40"
OP_IF = b"\x04\x40"
OP_IF_I32 = b"\x04\x7f"
OP_ELSE = b"\x05"
OP_END = b"\x0b"
OP_BR_0 = b"\x0c\x00"
OP_BR_IF_1 = b"\x0d\x01"
OP_RETURN = b"\x0f"
OP_SELECT = b"\x1b"
OP_EQ = b"\x46"
OP_NE = b"\x47"
OP_LT_S = b"\x48"
OP_LT_U = b"\x49"
OP_GT_S = b"\x4a"
OP_GT_U = b"\x4b"
OP_LE_S = b"\x4c"
OP_GE_S = b"\x4e"
OP_GE_U = b"\x4f"
OP_ADD = b"\x6a"
OP_SUB = b"\x6b"
OP_MUL = b"\x6c"
OP_AND = b"\x71"
OP_OR = b"\x72"
OP_XOR = b"\x73"
OP_SHL = b"\x74"
OP_SHR_U = b"\x76"
OP_MEM_SIZE = b"\x3f\x00"


def _clamp255_code(local_idx: int) -> bytes:
    """Emit Wasm clamping signed i32 local_idx into [0, 255] and storing back."""
    return b"".join([
        # if (v < 0) v = 0
        _lget(local_idx), _s32(0), OP_LT_S,
        OP_IF,
        _s32(0), _lset(local_idx),
        OP_END,
        # if (v > 255) v = 255
        _lget(local_idx), _s32(255), OP_GT_S,
        OP_IF,
        _s32(255), _lset(local_idx),
        OP_END,
    ])


def _build_calc_pixel_v1() -> bytes:
    """Internal func 6 for v1: warm amber/sepia gradient + 4x4 swatch grid + tone bar.

    params: 0=gx, 1=gy, 2=tone
    locals: 3=tx, 4=ty, 5=r, 6=g, 7=b, 8=step, 9=sx, 10=sy
    returns: packed little-endian RGBA8 word (R | G<<8 | B<<16 | 0xFF<<24)
    """
    code = b"".join([
        # tx = gx & 255; ty = gy & 255
        _lget(0), _s32(255), OP_AND, _lset(3),
        _lget(1), _s32(255), OP_AND, _lset(4),

        # Warm amber/sepia base gradient:
        # r = 110 + (tx >> 1) + tone * 8
        _s32(110), _lget(3), _s32(1), OP_SHR_U, OP_ADD,
        _lget(2), _s32(3), OP_SHL, OP_ADD, _lset(5),
        # g = 52 + ((tx + ty) >> 2) + tone * 7
        _s32(52), _lget(3), _lget(4), OP_ADD, _s32(2), OP_SHR_U, OP_ADD,
        _lget(2), _s32(7), OP_MUL, OP_ADD, _lset(6),
        # b = 16 + (ty >> 3) + tone * 4
        _s32(16), _lget(4), _s32(3), OP_SHR_U, OP_ADD,
        _lget(2), _s32(2), OP_SHL, OP_ADD, _lset(7),

        # Swatch calibration grid: tx in [24, 216), ty in [24, 152) (6 x 4 blocks of 32x32)
        _lget(3), _s32(24), OP_GE_S,
        _lget(3), _s32(216), OP_LT_S, OP_AND,
        _lget(4), _s32(24), OP_GE_S, OP_AND,
        _lget(4), _s32(152), OP_LT_S, OP_AND,
        OP_IF,
            # sx = (tx - 24) & 31; sy = (ty - 24) & 31
            _lget(3), _s32(24), OP_SUB, _s32(31), OP_AND, _lset(9),
            _lget(4), _s32(24), OP_SUB, _s32(31), OP_AND, _lset(10),
            # Grid border (sx == 0 || sy == 0)
            _lget(9), _s32(0), OP_EQ,
            _lget(10), _s32(0), OP_EQ, OP_OR,
            OP_IF,
                _s32(62), _lset(5),
                _s32(36), _lset(6),
                _s32(14), _lset(7),
            OP_ELSE,
                # step = ((tx - 24) >> 5) + ((ty - 24) >> 5)  (0..8)
                _lget(3), _s32(24), OP_SUB, _s32(5), OP_SHR_U,
                _lget(4), _s32(24), OP_SUB, _s32(5), OP_SHR_U,
                OP_ADD, _lset(8),
                # r = 92 + step * 18 + tone * 6
                _s32(92), _lget(8), _s32(18), OP_MUL, OP_ADD,
                _lget(2), _s32(6), OP_MUL, OP_ADD, _lset(5),
                # g = 44 + step * 15 + tone * 5
                _s32(44), _lget(8), _s32(15), OP_MUL, OP_ADD,
                _lget(2), _s32(5), OP_MUL, OP_ADD, _lset(6),
                # b = 14 + step * 8 + tone * 3
                _s32(14), _lget(8), _s32(3), OP_SHL, OP_ADD,
                _lget(2), _s32(3), OP_MUL, OP_ADD, _lset(7),
            OP_END,
        OP_END,

        # Bottom 5-step warm tone ramp bar: ty in [188, 236), tx in [24, 224) (width 40 each)
        _lget(4), _s32(188), OP_GE_S,
        _lget(4), _s32(236), OP_LT_S, OP_AND,
        _lget(3), _s32(24), OP_GE_S, OP_AND,
        _lget(3), _s32(224), OP_LT_S, OP_AND,
        OP_IF,
            # step = ((tx - 24) * 5) / 200 approximated by ((tx - 24) * 26) >> 10
            # Wait: exact 0..4 using comparisons for 40px bands.
            _lget(3), _s32(24), OP_SUB, _lset(9),
            _s32(0), _lset(8),
            _lget(9), _s32(40), OP_GE_S, OP_IF, _s32(1), _lset(8), OP_END,
            _lget(9), _s32(80), OP_GE_S, OP_IF, _s32(2), _lset(8), OP_END,
            _lget(9), _s32(120), OP_GE_S, OP_IF, _s32(3), _lset(8), OP_END,
            _lget(9), _s32(160), OP_GE_S, OP_IF, _s32(4), _lset(8), OP_END,
            # sy = tx - (24 + step * 40) (offset inside band 0..39)
            _lget(9), _lget(8), _s32(40), OP_MUL, OP_SUB, _lset(10),
            # Highlight active tone band border
            _lget(8), _lget(2), OP_EQ,
            _lget(4), _s32(191), OP_LT_S,
            _lget(4), _s32(233), OP_GE_S, OP_OR,
            _lget(10), _s32(3), OP_LT_S, OP_OR,
            _lget(10), _s32(37), OP_GE_S, OP_OR,
            OP_AND,
            OP_IF,
                _s32(255), _lset(5),
                _s32(244), _lset(6),
                _s32(204), _lset(7),
            OP_ELSE,
                _s32(84), _lget(8), _s32(40), OP_MUL, OP_ADD, _lset(5),
                _s32(42), _lget(8), _s32(34), OP_MUL, OP_ADD, _lset(6),
                _s32(12), _lget(8), _s32(18), OP_MUL, OP_ADD, _lset(7),
            OP_END,
        OP_END,

        _clamp255_code(5),
        _clamp255_code(6),
        _clamp255_code(7),

        # pack r | (g << 8) | (b << 16) | 0xFF000000
        _lget(5),
        _lget(6), _s32(8), OP_SHL, OP_OR,
        _lget(7), _s32(16), OP_SHL, OP_OR,
        _s32(0xFF000000), OP_OR,
    ])
    return _func_body([(8, I32)], code)


def _build_calc_pixel_v2() -> bytes:
    """Internal func 6 for v2: cool cyan/cobalt gradient + checker + tone bar.

    params: 0=gx, 1=gy, 2=tone
    locals: 3=tx, 4=ty, 5=r, 6=g, 7=b, 8=step, 9=sx, 10=sy
    returns: packed little-endian RGBA8 word (R | G<<8 | B<<16 | 0xFF<<24)
    """
    code = b"".join([
        # tx = gx & 255; ty = gy & 255
        _lget(0), _s32(255), OP_AND, _lset(3),
        _lget(1), _s32(255), OP_AND, _lset(4),

        # Cool cyan/cobalt base gradient:
        # r = 12 + (ty >> 3) + tone * 4
        _s32(12), _lget(4), _s32(3), OP_SHR_U, OP_ADD,
        _lget(2), _s32(2), OP_SHL, OP_ADD, _lset(5),
        # g = 68 + ((tx + ty) >> 2) + tone * 8
        _s32(68), _lget(3), _lget(4), OP_ADD, _s32(2), OP_SHR_U, OP_ADD,
        _lget(2), _s32(3), OP_SHL, OP_ADD, _lset(6),
        # b = 124 + (tx >> 1) + tone * 10
        _s32(124), _lget(3), _s32(1), OP_SHR_U, OP_ADD,
        _lget(2), _s32(10), OP_MUL, OP_ADD, _lset(7),

        # Checkerboard overlay in calibration zone: tx in [16, 240), ty in [16, 168)
        _lget(3), _s32(16), OP_GE_S,
        _lget(3), _s32(240), OP_LT_S, OP_AND,
        _lget(4), _s32(16), OP_GE_S, OP_AND,
        _lget(4), _s32(168), OP_LT_S, OP_AND,
        OP_IF,
            # sx = ((tx >> 4) ^ (ty >> 4)) & 1
            _lget(3), _s32(4), OP_SHR_U,
            _lget(4), _s32(4), OP_SHR_U,
            OP_XOR, _s32(1), OP_AND,
            OP_IF,
                _lget(5), _s32(18), OP_ADD, _lset(5),
                _lget(6), _s32(44), OP_ADD, _lset(6),
                _lget(7), _s32(48), OP_ADD, _lset(7),
            OP_ELSE,
                _lget(5), _s32(4), OP_SUB, _lset(5),
                _lget(6), _s32(22), OP_SUB, _lset(6),
                _lget(7), _s32(18), OP_SUB, _lset(7),
            OP_END,
        OP_END,

        # Bottom 5-step cool cyan/cobalt ramp bar: ty in [188, 236), tx in [24, 224)
        _lget(4), _s32(188), OP_GE_S,
        _lget(4), _s32(236), OP_LT_S, OP_AND,
        _lget(3), _s32(24), OP_GE_S, OP_AND,
        _lget(3), _s32(224), OP_LT_S, OP_AND,
        OP_IF,
            _lget(3), _s32(24), OP_SUB, _lset(9),
            _s32(0), _lset(8),
            _lget(9), _s32(40), OP_GE_S, OP_IF, _s32(1), _lset(8), OP_END,
            _lget(9), _s32(80), OP_GE_S, OP_IF, _s32(2), _lset(8), OP_END,
            _lget(9), _s32(120), OP_GE_S, OP_IF, _s32(3), _lset(8), OP_END,
            _lget(9), _s32(160), OP_GE_S, OP_IF, _s32(4), _lset(8), OP_END,
            _lget(9), _lget(8), _s32(40), OP_MUL, OP_SUB, _lset(10),
            # Highlight active tone band border in bright ice-white
            _lget(8), _lget(2), OP_EQ,
            _lget(4), _s32(191), OP_LT_S,
            _lget(4), _s32(233), OP_GE_S, OP_OR,
            _lget(10), _s32(3), OP_LT_S, OP_OR,
            _lget(10), _s32(37), OP_GE_S, OP_OR,
            OP_AND,
            OP_IF,
                _s32(224), _lset(5),
                _s32(250), _lset(6),
                _s32(255), _lset(7),
            OP_ELSE,
                _s32(10), _lget(8), _s32(16), OP_MUL, OP_ADD, _lset(5),
                _s32(52), _lget(8), _s32(42), OP_MUL, OP_ADD, _lset(6),
                _s32(104), _lget(8), _s32(36), OP_MUL, OP_ADD, _lset(7),
            OP_END,
        OP_END,

        _clamp255_code(5),
        _clamp255_code(6),
        _clamp255_code(7),

        _lget(5),
        _lget(6), _s32(8), OP_SHL, OP_OR,
        _lget(7), _s32(16), OP_SHL, OP_OR,
        _s32(0xFF000000), OP_OR,
    ])
    return _func_body([(8, I32)], code)


def build_tonecheck_wasm(variant: str) -> bytes:
    """Emit a deterministic valid zero-import Wasm ABI 1.0 module for variant 'v1' or 'v2'."""
    if variant not in VARIANTS:
        raise ValueError(f"Unsupported ToneCheck variant: {variant!r} (expected {VARIANTS})")
    variant_id = 1 if variant == "v1" else 2

    # Function types:
    #   0: () -> (i32)                                     sh_abi_version
    #   1: (i32) -> (i32)                                  sh_alloc, sh_close
    #   2: (i32, i32) -> ()                                sh_free
    #   3: (i32, i32, i32, i32, i32, i32) -> (i32)         sh_dispatch
    #   4: (i32, i32, i32, i32, i32, i32, i32) -> (i32)    sh_render_tile
    #   5: (i32, i32, i32) -> (i32)                        internal calc_pixel
    type_sec = _section(
        1,
        _vec([
            bytes([FUNCTYPE]) + _vec([]) + _vec([bytes([I32])]),
            bytes([FUNCTYPE]) + _vec([bytes([I32])]) + _vec([bytes([I32])]),
            bytes([FUNCTYPE]) + _vec([bytes([I32]), bytes([I32])]) + _vec([]),
            bytes([FUNCTYPE]) + _vec([bytes([I32])] * 6) + _vec([bytes([I32])]),
            bytes([FUNCTYPE]) + _vec([bytes([I32])] * 7) + _vec([bytes([I32])]),
            bytes([FUNCTYPE]) + _vec([bytes([I32])] * 3) + _vec([bytes([I32])]),
        ]),
    )

    # Functions:
    #   0 = sh_abi_version
    #   1 = sh_alloc
    #   2 = sh_free
    #   3 = sh_dispatch
    #   4 = sh_close
    #   5 = sh_render_tile
    #   6 = calc_pixel (internal, NOT exported)
    func_sec = _section(3, _vec([b"\x00", b"\x01", b"\x02", b"\x03", b"\x01", b"\x04", b"\x05"]))

    # Memory 0: initial=8 pages (512 KiB), max=16 pages (1 MiB)
    mem_sec = _section(5, _vec([b"\x01" + _uleb128(MEM_INITIAL_PAGES) + _uleb128(MEM_MAX_PAGES)]))

    # Globals:
    #   0: mut i32 bump       = 64
    #   1: mut i32 last_ptr   = 0
    #   2: mut i32 last_len   = 0
    #   3: mut i32 tone_level = 2
    #   4: mut i32 doc_rev    = 0
    global_sec = _section(
        6,
        _vec([
            bytes([I32, 0x01]) + _s32(HEAP_BASE) + OP_END,
            bytes([I32, 0x01]) + _s32(0) + OP_END,
            bytes([I32, 0x01]) + _s32(0) + OP_END,
            bytes([I32, 0x01]) + _s32(DEFAULT_TONE_LEVEL) + OP_END,
            bytes([I32, 0x01]) + _s32(0) + OP_END,
        ]),
    )

    # Exact 7 exports required by ABI 1.0 viewport-tile contract (feat=0x0001).
    export_sec = _section(
        7,
        _vec([
            _name("memory") + b"\x02" + _uleb128(0),
            _name("sh_abi_version") + b"\x00" + _uleb128(0),
            _name("sh_alloc") + b"\x00" + _uleb128(1),
            _name("sh_free") + b"\x00" + _uleb128(2),
            _name("sh_dispatch") + b"\x00" + _uleb128(3),
            _name("sh_close") + b"\x00" + _uleb128(4),
            _name("sh_render_tile") + b"\x00" + _uleb128(5),
        ]),
    )

    # func 0: sh_abi_version() -> 0x00010000
    body_abi = _func_body([], _s32(ABI_VERSION_V10))

    # func 1: sh_alloc(len: i32) -> i32
    # locals: 0=len, 1=aligned, 2=ptr, 3=new_end, 4=mem_bytes
    code_alloc = b"".join([
        _lget(0), _s32(0), OP_LE_S,
        OP_IF, _s32(0), OP_RETURN, OP_END,
        _lget(0), _s32(7), OP_ADD, _s32(-8), OP_AND, _lset(1),
        _lget(1), _lget(0), OP_LT_U,
        OP_IF, _s32(0), OP_RETURN, OP_END,
        _gget(0), _lset(2),
        _lget(2), _lget(1), OP_ADD, _lset(3),
        OP_MEM_SIZE, _s32(16), OP_SHL, _lset(4),
        _lget(3), _lget(2), OP_LT_U,
        _lget(3), _lget(4), OP_GT_U, OP_OR,
        OP_IF, _s32(0), OP_RETURN, OP_END,
        _lget(3), _gset(0),
        _lget(2), _gset(1),
        _lget(1), _gset(2),
        _lget(2),
    ])
    body_alloc = _func_body([(4, I32)], code_alloc)

    # func 2: sh_free(ptr: i32, len: i32) -> ()
    code_free = b"".join([
        _lget(0), _s32(0), OP_NE,
        _lget(0), _gget(1), OP_EQ, OP_AND,
        _lget(1), _s32(7), OP_ADD, _s32(-8), OP_AND,
        _gget(2), OP_EQ, OP_AND,
        OP_IF,
            _lget(0), _gset(0),
            _s32(0), _gset(1),
            _s32(0), _gset(2),
        OP_END,
    ])
    body_free = _func_body([], code_free)

    # func 3: sh_dispatch(handle, op, req_ptr, req_len, resp_ptr, resp_cap) -> i32
    # Accepts op=1, optional 1-byte tone_level (0..4; keeps current if req_len==0).
    # Returns 8B BE: [variant(u8), tone_level(u8), 0, 0, fnv1a32(u32 BE)].
    # locals: 6=mem_bytes, 7=val, 8=x, 9=y, 10=hash, 11=px
    code_dispatch = b"".join([
        OP_MEM_SIZE, _s32(16), OP_SHL, _lset(6),
        # if (req_len < 0 || resp_cap < 8 || resp_ptr <= 0) return -3
        _lget(3), _s32(0), OP_LT_S,
        _lget(5), _s32(8), OP_LT_S, OP_OR,
        _lget(4), _s32(0), OP_LE_S, OP_OR,
        OP_IF, _s32(-3), OP_RETURN, OP_END,
        # if (resp_ptr > mem_bytes || (mem_bytes - resp_ptr) < 8) return -3
        _lget(4), _lget(6), OP_GT_U,
        _lget(6), _lget(4), OP_SUB, _s32(8), OP_LT_U, OP_OR,
        OP_IF, _s32(-3), OP_RETURN, OP_END,
        # if (req_len > 0 && (req_ptr <= 0 || req_ptr > mem_bytes || (mem_bytes - req_ptr) < req_len)) return -3
        _lget(3), _s32(0), OP_GT_S,
        OP_IF,
            _lget(2), _s32(0), OP_LE_S,
            _lget(2), _lget(6), OP_GT_U, OP_OR,
            _lget(6), _lget(2), OP_SUB, _lget(3), OP_LT_U, OP_OR,
            OP_IF, _s32(-3), OP_RETURN, OP_END,
        OP_END,
        # if (op != 1) return -2
        _lget(1), _s32(1), OP_NE,
        OP_IF, _s32(-2), OP_RETURN, OP_END,
        # if (req_len >= 1): val = load8_u(req_ptr); if (val > 4) return -4; tone_level = val
        _lget(3), _s32(1), OP_GE_S,
        OP_IF,
            _lget(2), _i32_load8_u(0), _lset(7),
            _lget(7), _s32(MAX_TONE_LEVEL), OP_GT_U,
            OP_IF, _s32(-4), OP_RETURN, OP_END,
            _lget(7), _gset(3),
        OP_END,
        # doc_rev = (doc_rev + 1) & 0xFF
        _gget(4), _s32(1), OP_ADD, _s32(0xFF), OP_AND, _gset(4),
        # Compute FNV-1a 32-bit over full 256x256 RGBA8 tile at (0, 0).
        _s32(FNV1A_OFFSET), _lset(10),
        _s32(0), _lset(9),
        OP_BLOCK,
        OP_LOOP,
            _lget(9), _s32(256), OP_GE_U, OP_BR_IF_1,
            _s32(0), _lset(8),
            OP_BLOCK,
            OP_LOOP,
                _lget(8), _s32(256), OP_GE_U, OP_BR_IF_1,
                # px = calc_pixel(x, y, tone_level)
                _lget(8), _lget(9), _gget(3), _call(6), _lset(11),
                # hash = (hash ^ R) * PRIME
                _lget(10), _lget(11), _s32(255), OP_AND, OP_XOR, _s32(FNV1A_PRIME), OP_MUL, _lset(10),
                # hash = (hash ^ G) * PRIME
                _lget(10), _lget(11), _s32(8), OP_SHR_U, _s32(255), OP_AND, OP_XOR, _s32(FNV1A_PRIME), OP_MUL, _lset(10),
                # hash = (hash ^ B) * PRIME
                _lget(10), _lget(11), _s32(16), OP_SHR_U, _s32(255), OP_AND, OP_XOR, _s32(FNV1A_PRIME), OP_MUL, _lset(10),
                # hash = (hash ^ A) * PRIME
                _lget(10), _lget(11), _s32(24), OP_SHR_U, _s32(255), OP_AND, OP_XOR, _s32(FNV1A_PRIME), OP_MUL, _lset(10),
                _lget(8), _s32(1), OP_ADD, _lset(8),
                OP_BR_0,
            OP_END,
            OP_END,
            _lget(9), _s32(1), OP_ADD, _lset(9),
            OP_BR_0,
        OP_END,
        OP_END,
        # Write 8B BE response: [variant, tone_level, 0, 0, hash BE]
        _lget(4), _s32(variant_id), _i32_store8(0),
        _lget(4), _gget(3), _i32_store8(1),
        _lget(4), _s32(0), _i32_store8(2),
        _lget(4), _s32(0), _i32_store8(3),
        _lget(4), _lget(10), _s32(24), OP_SHR_U, _i32_store8(4),
        _lget(4), _lget(10), _s32(16), OP_SHR_U, _i32_store8(5),
        _lget(4), _lget(10), _s32(8), OP_SHR_U, _i32_store8(6),
        _lget(4), _lget(10), _i32_store8(7),
        _s32(8),
    ])
    body_dispatch = _func_body([(6, I32)], code_dispatch)

    # func 4: sh_close(handle: i32) -> i32
    code_close = b"".join([
        _s32(HEAP_BASE), _gset(0),
        _s32(0), _gset(1),
        _s32(0), _gset(2),
        _s32(DEFAULT_TONE_LEVEL), _gset(3),
        _s32(0), _gset(4),
        _s32(0),
    ])
    body_close = _func_body([], code_close)

    # func 5: sh_render_tile(handle, x, y, w, h, out_ptr, out_cap) -> i32
    # params: 0=handle, 1=x, 2=y, 3=w, 4=h, 5=out_ptr, 6=out_cap
    # locals: 7=need, 8=mem_bytes, 9=rx, 10=ry, 11=dst
    code_render = b"".join([
        # if (w < 1 || w > 256 || h < 1 || h > 256) return -1
        _lget(3), _s32(1), OP_LT_S,
        _lget(3), _s32(256), OP_GT_S, OP_OR,
        _lget(4), _s32(1), OP_LT_S, OP_OR,
        _lget(4), _s32(256), OP_GT_S, OP_OR,
        OP_IF, _s32(-1), OP_RETURN, OP_END,
        # need = (w * h) << 2
        _lget(3), _lget(4), OP_MUL, _s32(2), OP_SHL, _lset(7),
        OP_MEM_SIZE, _s32(16), OP_SHL, _lset(8),
        # if (out_ptr <= 0 || out_cap < need || out_ptr > mem_bytes || (mem_bytes - out_ptr) < need) return -3
        _lget(5), _s32(0), OP_LE_S,
        _lget(6), _lget(7), OP_LT_S, OP_OR,
        _lget(5), _lget(8), OP_GT_U, OP_OR,
        _lget(8), _lget(5), OP_SUB, _lget(7), OP_LT_U, OP_OR,
        OP_IF, _s32(-3), OP_RETURN, OP_END,
        # dst = out_ptr; for ry in 0..h-1: for rx in 0..w-1: store32(dst, calc_pixel(x+rx, y+ry, tone)); dst+=4
        _lget(5), _lset(11),
        _s32(0), _lset(10),
        OP_BLOCK,
        OP_LOOP,
            _lget(10), _lget(4), OP_GE_U, OP_BR_IF_1,
            _s32(0), _lset(9),
            OP_BLOCK,
            OP_LOOP,
                _lget(9), _lget(3), OP_GE_U, OP_BR_IF_1,
                _lget(11),
                _lget(1), _lget(9), OP_ADD,
                _lget(2), _lget(10), OP_ADD,
                _gget(3),
                _call(6),
                _i32_store(0),
                _lget(11), _s32(4), OP_ADD, _lset(11),
                _lget(9), _s32(1), OP_ADD, _lset(9),
                OP_BR_0,
            OP_END,
            OP_END,
            _lget(10), _s32(1), OP_ADD, _lset(10),
            OP_BR_0,
        OP_END,
        OP_END,
        _lget(7),
    ])
    body_render = _func_body([(5, I32)], code_render)

    body_calc = _build_calc_pixel_v1() if variant == "v1" else _build_calc_pixel_v2()

    code_sec = _section(
        10,
        _vec([
            body_abi,
            body_alloc,
            body_free,
            body_dispatch,
            body_close,
            body_render,
            body_calc,
        ]),
    )

    return WASM_MAGIC_VERSION + type_sec + func_sec + mem_sec + global_sec + export_sec + code_sec


def probe_wasm_in_jsc(
    wasm_path: Path,
    tone_level: int = DEFAULT_TONE_LEVEL,
    *,
    jsc_path: Path = DEFAULT_JSC_PATH,
) -> dict:
    """Validate a ToneCheck .wasm module in macOS JavaScriptCore and return telemetry."""
    js = f"""
const buf = readFile({str(wasm_path)!r}, "binary");
const mod = new WebAssembly.Module(buf);
const imports = WebAssembly.Module.imports(mod);
const exportsList = WebAssembly.Module.exports(mod).map(e => e.name).sort();
const inst = new WebAssembly.Instance(mod, {{}});
const ex = inst.exports;
const abi = ex.sh_abi_version();
const memBytes = ex.memory.buffer.byteLength;
const reqPtr = ex.sh_alloc(1);
const respPtr = ex.sh_alloc(8);
const tilePtr = ex.sh_alloc(256 * 256 * 4);
const mem = new Uint8Array(ex.memory.buffer);
mem[reqPtr] = {tone_level};
const drc = ex.sh_dispatch(1, 1, reqPtr, 1, respPtr, 8);
const rrc = ex.sh_render_tile(1, 0, 0, 256, 256, tilePtr, 256 * 256 * 4);
const resp = Array.from(mem.subarray(respPtr, respPtr + 8));
const tile = mem.subarray(tilePtr, tilePtr + 256 * 256 * 4);
let h = 0x811c9dc5 >>> 0;
for (let i = 0; i < tile.length; i++) {{
  h ^= tile[i];
  h = Math.imul(h, 0x01000193) >>> 0;
}}
let rSum = 0, gSum = 0, bSum = 0;
for (let i = 0; i < tile.length; i += 4) {{
  rSum += tile[i];
  gSum += tile[i + 1];
  bSum += tile[i + 2];
}}
const respFnv = (((resp[4] << 24) >>> 0) | (resp[5] << 16) | (resp[6] << 8) | resp[7]) >>> 0;
print(JSON.stringify({{
  imports: imports.length,
  exports: exportsList,
  abi,
  memBytes,
  reqPtr,
  respPtr,
  tilePtr,
  drc,
  rrc,
  variant: resp[0],
  tone: resp[1],
  respFnv: respFnv.toString(16).padStart(8, "0"),
  tileFnv: h.toString(16).padStart(8, "0"),
  avgR: Math.round(rSum / 65536),
  avgG: Math.round(gSum / 65536),
  avgB: Math.round(bSum / 65536),
  closeRc: ex.sh_close(1)
}}));
"""
    proc = subprocess.run([str(jsc_path), "-e", js], capture_output=True, text=True, timeout=10.0)
    if proc.returncode != 0:
        raise RuntimeError(f"jsc failed ({proc.returncode}): {proc.stderr or proc.stdout}")
    return json.loads(proc.stdout.strip().splitlines()[-1])


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--variant", choices=VARIANTS, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--validate", action="store_true", help="Validate output in macOS jsc")
    args = parser.parse_args()

    wasm = build_tonecheck_wasm(args.variant)
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_bytes(wasm)
    digest = hashlib.sha256(wasm).hexdigest()
    print(f"Wrote {args.output}: variant={args.variant} size={len(wasm)} sha256={digest}")
    if args.validate:
        info = probe_wasm_in_jsc(args.output)
        if info["imports"] != 0 or info["abi"] != ABI_VERSION_V10:
            raise SystemExit(f"Validation failed: {info}")
        if info["respFnv"] != info["tileFnv"]:
            raise SystemExit(f"FNV mismatch: {info}")
        print(f"jsc validated: {json.dumps(info, sort_keys=True)}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
