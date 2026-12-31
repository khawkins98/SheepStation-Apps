"""Deterministic pure-Python builder for the TypeCheck ABI 1.0 zero-import Wasm module.

Implements bounded byte transforms only (no graphics, no tile exports):
  - op=1: ASCII uppercase ('a'-'z' -> 'A'-'Z')
  - op=2: reverse bytes
  - op=3: ASCII stats + FNV-1a 32-bit checksum ("LEN=%u WORDS=%u VOWELS=%u FNV=%08x")

Exports exact 6 symbols:
  memory, sh_abi_version, sh_alloc, sh_free, sh_dispatch, sh_close
Memory: initial=4 pages (256 KiB), explicit max=16 pages (1 MiB).
"""
from __future__ import annotations

import hashlib
from pathlib import Path
import sys

WASM_MAGIC_VERSION = b"\x00asm\x01\x00\x00\x00"
I32 = 0x7F
VOID = 0x40
FUNCTYPE = 0x60

ABI_VERSION_V10 = 0x00010000
ABI_VERSION = ABI_VERSION_V10
INITIAL_PAGES = 4
MAX_PAGES = 16

OP_UPPER = 1
OP_REVERSE = 2
OP_STATS = 3

TYPECHECK_INPUT_BYTES = b"Classic Mac OS 9 Hybrid Text 2026"

FNV1A_OFFSET = 0x811C9DC5
FNV1A_PRIME = 0x01000193


def fnv1a32(data: bytes) -> int:
    h = FNV1A_OFFSET
    for b in data:
        h = ((h ^ b) * FNV1A_PRIME) & 0xFFFFFFFF
    return h


def expected_transform(op: int, data: bytes) -> bytes:
    """Reference Python implementation matching the emitted Wasm module byte-for-byte."""
    if op == OP_UPPER:
        return bytes(b - 32 if 0x61 <= b <= 0x7A else b for b in data)
    if op == OP_REVERSE:
        return data[::-1]
    if op == OP_STATS:
        words = 0
        vowels = 0
        in_word = False
        for b in data:
            is_space = b in (0x20, 0x09, 0x0A, 0x0D)
            if is_space:
                in_word = False
            elif not in_word:
                words += 1
                in_word = True
            low = b | 0x20
            if low in (ord("a"), ord("e"), ord("i"), ord("o"), ord("u")):
                vowels += 1
        fnv = fnv1a32(data)
        return f"LEN={len(data)} WORDS={words} VOWELS={vowels} FNV={fnv:08x}".encode("ascii")
    raise ValueError(f"Unsupported TypeCheck op: {op}")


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
            return bytes(out)


def _sleb128(value: int) -> bytes:
    out = bytearray()
    while True:
        byte = value & 0x7F
        value >>= 7
        if (value == 0 and (byte & 0x40) == 0) or (value == -1 and (byte & 0x40) != 0):
            out.append(byte)
            return bytes(out)
        out.append(byte | 0x80)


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


def _lg(idx: int) -> bytes:
    return b"\x20" + _uleb128(idx)


def _ls(idx: int) -> bytes:
    return b"\x21" + _uleb128(idx)


def _gg(idx: int) -> bytes:
    return b"\x23" + _uleb128(idx)


def _gs(idx: int) -> bytes:
    return b"\x24" + _uleb128(idx)


def _call(idx: int) -> bytes:
    return b"\x10" + _uleb128(idx)


def _load8_u(offset: int = 0) -> bytes:
    return b"\x2d\x00" + _uleb128(offset)


def _store8(offset: int = 0) -> bytes:
    return b"\x3a\x00" + _uleb128(offset)


def _emit_ascii_stores(dst_local: int, text: str) -> bytes:
    """Emit literal byte stores at dst_local and advance dst_local by len(text)."""
    chunks = []
    for i, ch in enumerate(text.encode("ascii")):
        chunks.append(_lg(dst_local) + _s32(ch) + _store8(i))
    chunks.append(_lg(dst_local) + _s32(len(text)) + b"\x6a" + _ls(dst_local))
    return b"".join(chunks)


def build_typecheck_wasm() -> bytes:
    """Build the deterministic TypeCheck ABI 1.0 .wasm module (exact 6 exports)."""
    # Types:
    #   0: () -> (i32)                              sh_abi_version
    #   1: (i32) -> (i32)                           sh_alloc, sh_close, dec_len
    #   2: (i32, i32) -> ()                         sh_free
    #   3: (i32, i32, i32, i32, i32, i32) -> (i32)  sh_dispatch
    #   4: (i32, i32) -> (i32)                      write_dec, write_hex8
    type_sec = _section(
        1,
        _vec([
            bytes([FUNCTYPE]) + _vec([]) + _vec([bytes([I32])]),
            bytes([FUNCTYPE]) + _vec([bytes([I32])]) + _vec([bytes([I32])]),
            bytes([FUNCTYPE]) + _vec([bytes([I32]), bytes([I32])]) + _vec([]),
            bytes([FUNCTYPE]) + _vec([bytes([I32])] * 6) + _vec([bytes([I32])]),
            bytes([FUNCTYPE]) + _vec([bytes([I32]), bytes([I32])]) + _vec([bytes([I32])]),
        ]),
    )

    # Functions:
    #   0: sh_abi_version
    #   1: sh_alloc
    #   2: sh_free
    #   3: sh_dispatch
    #   4: sh_close
    #   5: dec_len(val) -> digit_count        (internal)
    #   6: write_dec(dst, val) -> new_dst   (internal)
    #   7: write_hex8(dst, val) -> new_dst  (internal)
    func_sec = _section(3, _vec([b"\x00", b"\x01", b"\x02", b"\x03", b"\x01", b"\x01", b"\x04", b"\x04"]))

    # Memory 0: initial=4 pages (256 KiB), explicit max=16 pages (1 MiB).
    # Bytes 0..31 are reserved scratch for write_dec; bump allocator starts at 64.
    mem_sec = _section(5, _vec([b"\x01" + _uleb128(INITIAL_PAGES) + _uleb128(MAX_PAGES)]))

    # Globals: bump=64, last_ptr=0, last_len=0
    global_sec = _section(
        6,
        _vec([
            bytes([I32, 0x01]) + _s32(64) + b"\x0b",
            bytes([I32, 0x01]) + _s32(0) + b"\x0b",
            bytes([I32, 0x01]) + _s32(0) + b"\x0b",
        ]),
    )

    # Exact 6 exports (zero imports, no start section).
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

    # func 0: sh_abi_version() -> 0x00010000
    body_abi = _func_body([], _s32(ABI_VERSION_V10))

    # func 1: sh_alloc(len: i32) -> i32
    # locals: 0=len, 1=aligned, 2=ptr, 3=new_end, 4=mem_bytes
    code_alloc = b"".join([
        _lg(0), _s32(0), b"\x4c",  # len <= 0
        b"\x04", bytes([VOID]), _s32(0), b"\x0f", b"\x0b",
        # aligned = (len + 7) & ~7
        _lg(0), _s32(7), b"\x6a", _s32(-8), b"\x71", _ls(1),
        _lg(1), _lg(0), b"\x49",  # aligned <u len
        b"\x04", bytes([VOID]), _s32(0), b"\x0f", b"\x0b",
        _gg(0), _ls(2),
        _lg(2), _lg(1), b"\x6a", _ls(3),
        b"\x3f\x00", _s32(16), b"\x74", _ls(4),
        _lg(3), _lg(2), b"\x49",  # new_end <u ptr
        _lg(3), _lg(4), b"\x4b",  # new_end >u mem_bytes
        b"\x72",
        b"\x04", bytes([VOID]), _s32(0), b"\x0f", b"\x0b",
        _lg(3), _gs(0),
        _lg(2), _gs(1),
        _lg(1), _gs(2),
        _lg(2),
    ])
    body_alloc = _func_body([(4, I32)], code_alloc)

    # func 2: sh_free(ptr, len) -> () (LIFO reclaim)
    code_free = b"".join([
        _lg(0), _s32(0), b"\x47",
        _lg(0), _gg(1), b"\x46",
        b"\x71",
        _lg(1), _s32(7), b"\x6a", _s32(-8), b"\x71",
        _gg(2), b"\x46",
        b"\x71",
        b"\x04", bytes([VOID]),
        _lg(0), _gs(0),
        _s32(0), _gs(1),
        _s32(0), _gs(2),
        b"\x0b",
    ])
    body_free = _func_body([], code_free)

    # func 5: dec_len(val: i32) -> i32
    # locals: 0=val, 1=n
    code_declen = b"".join([
        _lg(0), b"\x45",  # i32.eqz
        b"\x04", bytes([VOID]), _s32(1), b"\x0f", b"\x0b",
        _s32(0), _ls(1),
        b"\x02", bytes([VOID]),
        b"\x03", bytes([VOID]),
        _lg(0), b"\x45", b"\x0d\x01",
        _lg(0), _s32(10), b"\x6e", _ls(0),  # i32.div_u
        _lg(1), _s32(1), b"\x6a", _ls(1),
        b"\x0c\x00",
        b"\x0b",
        b"\x0b",
        _lg(1),
    ])
    body_declen = _func_body([(1, I32)], code_declen)

    # func 6: write_dec(dst: i32, val: i32) -> new_dst
    # locals: 0=dst, 1=val, 2=n, 3=i
    # Uses linear memory bytes 0..15 as reversed-digit scratch (bump starts at 64).
    code_writedec = b"".join([
        _lg(1), b"\x45",  # val == 0
        b"\x04", bytes([VOID]),
        _lg(0), _s32(ord("0")), _store8(0),
        _lg(0), _s32(1), b"\x6a", b"\x0f",
        b"\x0b",
        _s32(0), _ls(2),
        b"\x02", bytes([VOID]),
        b"\x03", bytes([VOID]),
        _lg(1), b"\x45", b"\x0d\x01",
        _lg(2),
        _lg(1), _s32(10), b"\x70", _s32(ord("0")), b"\x6a",  # '0' + (val %u 10)
        _store8(0),
        _lg(1), _s32(10), b"\x6e", _ls(1),
        _lg(2), _s32(1), b"\x6a", _ls(2),
        b"\x0c\x00",
        b"\x0b",
        b"\x0b",
        _lg(2), _ls(3),
        b"\x02", bytes([VOID]),
        b"\x03", bytes([VOID]),
        _lg(3), b"\x45", b"\x0d\x01",
        _lg(3), _s32(1), b"\x6b", _ls(3),
        _lg(0), _lg(3), _load8_u(0), _store8(0),
        _lg(0), _s32(1), b"\x6a", _ls(0),
        b"\x0c\x00",
        b"\x0b",
        b"\x0b",
        _lg(0),
    ])
    body_writedec = _func_body([(2, I32)], code_writedec)

    # func 7: write_hex8(dst: i32, val: i32) -> new_dst
    # locals: 0=dst, 1=val, 2=i, 3=nib
    code_writehex = b"".join([
        _s32(0), _ls(2),
        b"\x02", bytes([VOID]),
        b"\x03", bytes([VOID]),
        _lg(2), _s32(8), b"\x4f", b"\x0d\x01",  # i >=u 8
        # nib = (val >>u ((7 - i) * 4)) & 15
        _lg(1),
        _s32(7), _lg(2), b"\x6b", _s32(2), b"\x74",  # (7 - i) << 2
        b"\x76",  # i32.shr_u
        _s32(15), b"\x71", _ls(3),
        _lg(0), _lg(2), b"\x6a",
        _lg(3), _s32(10), b"\x49",  # nib <u 10
        b"\x04", bytes([I32]),
        _lg(3), _s32(ord("0")), b"\x6a",
        b"\x05",
        _lg(3), _s32(ord("a") - 10), b"\x6a",
        b"\x0b",
        _store8(0),
        _lg(2), _s32(1), b"\x6a", _ls(2),
        b"\x0c\x00",
        b"\x0b",
        b"\x0b",
        _lg(0), _s32(8), b"\x6a",
    ])
    body_writehex = _func_body([(2, I32)], code_writehex)

    # func 3: sh_dispatch(handle, op, req_ptr, req_len, resp_ptr, resp_cap) -> i32
    # params: 0=handle, 1=op, 2=req_ptr, 3=req_len, 4=resp_ptr, 5=resp_cap
    # locals: 6=i, 7=b, 8=mem_bytes, 9=words, 10=vowels, 11=in_word, 12=fnv, 13=out_len, 14=dst, 15=low
    code_dispatch = b"".join([
        # mem_bytes = memory.size(0) << 16
        b"\x3f\x00", _s32(16), b"\x74", _ls(8),
        # if (req_len < 0 || resp_cap < 0) return -3
        _lg(3), _s32(0), b"\x48",
        _lg(5), _s32(0), b"\x48",
        b"\x72",
        b"\x04", bytes([VOID]), _s32(-3), b"\x0f", b"\x0b",
        # if (resp_cap > 0 && (resp_ptr <= 0 || resp_ptr > mem_bytes || (mem_bytes - resp_ptr) < resp_cap)) return -3
        _lg(5), _s32(0), b"\x4a",
        b"\x04", bytes([VOID]),
        _lg(4), _s32(0), b"\x4c",
        _lg(4), _lg(8), b"\x4b",
        b"\x72",
        _lg(8), _lg(4), b"\x6b", _lg(5), b"\x49",
        b"\x72",
        b"\x04", bytes([VOID]), _s32(-3), b"\x0f", b"\x0b",
        b"\x0b",
        # if (req_len > 0 && (req_ptr <= 0 || req_ptr > mem_bytes || (mem_bytes - req_ptr) < req_len)) return -3
        _lg(3), _s32(0), b"\x4a",
        b"\x04", bytes([VOID]),
        _lg(2), _s32(0), b"\x4c",
        _lg(2), _lg(8), b"\x4b",
        b"\x72",
        _lg(8), _lg(2), b"\x6b", _lg(3), b"\x49",
        b"\x72",
        b"\x04", bytes([VOID]), _s32(-3), b"\x0f", b"\x0b",
        b"\x0b",

        # --- op == 1: ASCII uppercase ---
        _lg(1), _s32(OP_UPPER), b"\x46",
        b"\x04", bytes([VOID]),
        _lg(5), _lg(3), b"\x48",  # resp_cap < req_len -> -5
        b"\x04", bytes([VOID]), _s32(-5), b"\x0f", b"\x0b",
        _s32(0), _ls(6),
        b"\x02", bytes([VOID]),
        b"\x03", bytes([VOID]),
        _lg(6), _lg(3), b"\x4f", b"\x0d\x01",
        _lg(2), _lg(6), b"\x6a", _load8_u(0), _ls(7),
        _lg(7), _s32(0x61), b"\x4f",  # b >=u 'a'
        _lg(7), _s32(0x7A), b"\x4d",  # b <=u 'z'
        b"\x71",
        b"\x04", bytes([VOID]),
        _lg(7), _s32(32), b"\x6b", _ls(7),
        b"\x0b",
        _lg(4), _lg(6), b"\x6a", _lg(7), _store8(0),
        _lg(6), _s32(1), b"\x6a", _ls(6),
        b"\x0c\x00",
        b"\x0b",
        b"\x0b",
        _lg(3), b"\x0f",
        b"\x0b",

        # --- op == 2: reverse bytes ---
        _lg(1), _s32(OP_REVERSE), b"\x46",
        b"\x04", bytes([VOID]),
        _lg(5), _lg(3), b"\x48",  # resp_cap < req_len -> -5
        b"\x04", bytes([VOID]), _s32(-5), b"\x0f", b"\x0b",
        _s32(0), _ls(6),
        b"\x02", bytes([VOID]),
        b"\x03", bytes([VOID]),
        _lg(6), _lg(3), b"\x4f", b"\x0d\x01",
        _lg(4), _lg(6), b"\x6a",
        _lg(2), _lg(3), _s32(1), b"\x6b", _lg(6), b"\x6b", b"\x6a", _load8_u(0),
        _store8(0),
        _lg(6), _s32(1), b"\x6a", _ls(6),
        b"\x0c\x00",
        b"\x0b",
        b"\x0b",
        _lg(3), b"\x0f",
        b"\x0b",

        # --- op == 3: stats + FNV-1a checksum ---
        _lg(1), _s32(OP_STATS), b"\x46",
        b"\x04", bytes([VOID]),
        _s32(0), _ls(9),            # words = 0
        _s32(0), _ls(10),           # vowels = 0
        _s32(0), _ls(11),           # in_word = 0
        _s32(FNV1A_OFFSET), _ls(12),# fnv = offset basis
        _s32(0), _ls(6),            # i = 0
        b"\x02", bytes([VOID]),
        b"\x03", bytes([VOID]),
        _lg(6), _lg(3), b"\x4f", b"\x0d\x01",
        _lg(2), _lg(6), b"\x6a", _load8_u(0), _ls(7),
        # fnv = (fnv ^ b) * FNV1A_PRIME
        _lg(12), _lg(7), b"\x73", _s32(FNV1A_PRIME), b"\x6c", _ls(12),
        # is_space = (b == 0x20 || b == 0x09 || b == 0x0A || b == 0x0D)
        _lg(7), _s32(0x20), b"\x46",
        _lg(7), _s32(0x09), b"\x46", b"\x72",
        _lg(7), _s32(0x0A), b"\x46", b"\x72",
        _lg(7), _s32(0x0D), b"\x46", b"\x72",
        b"\x04", bytes([VOID]),
        _s32(0), _ls(11),
        b"\x05",
        _lg(11), b"\x45",
        b"\x04", bytes([VOID]),
        _lg(9), _s32(1), b"\x6a", _ls(9),
        _s32(1), _ls(11),
        b"\x0b",
        b"\x0b",
        # low = b | 0x20; if low in {a, e, i, o, u} vowels++
        _lg(7), _s32(0x20), b"\x72", _ls(15),
        _lg(15), _s32(ord("a")), b"\x46",
        _lg(15), _s32(ord("e")), b"\x46", b"\x72",
        _lg(15), _s32(ord("i")), b"\x46", b"\x72",
        _lg(15), _s32(ord("o")), b"\x46", b"\x72",
        _lg(15), _s32(ord("u")), b"\x46", b"\x72",
        b"\x04", bytes([VOID]),
        _lg(10), _s32(1), b"\x6a", _ls(10),
        b"\x0b",
        _lg(6), _s32(1), b"\x6a", _ls(6),
        b"\x0c\x00",
        b"\x0b",
        b"\x0b",
        # out_len = 4 + dec_len(req_len) + 7 + dec_len(words) + 8 + dec_len(vowels) + 5 + 8
        _s32(32),
        _lg(3), _call(5), b"\x6a",
        _lg(9), _call(5), b"\x6a",
        _lg(10), _call(5), b"\x6a",
        _ls(13),
        # if (resp_cap < out_len) return -5
        _lg(5), _lg(13), b"\x48",
        b"\x04", bytes([VOID]), _s32(-5), b"\x0f", b"\x0b",
        # Format into resp_ptr
        _lg(4), _ls(14),
        _emit_ascii_stores(14, "LEN="),
        _lg(14), _lg(3), _call(6), _ls(14),
        _emit_ascii_stores(14, " WORDS="),
        _lg(14), _lg(9), _call(6), _ls(14),
        _emit_ascii_stores(14, " VOWELS="),
        _lg(14), _lg(10), _call(6), _ls(14),
        _emit_ascii_stores(14, " FNV="),
        _lg(14), _lg(12), _call(7), _ls(14),
        _lg(13), b"\x0f",
        b"\x0b",

        # Unknown op -> -2
        _s32(-2),
    ])
    body_dispatch = _func_body([(10, I32)], code_dispatch)

    # func 4: sh_close(handle: i32) -> i32 (resets bump allocator)
    code_close = b"".join([
        _s32(64), _gs(0),
        _s32(0), _gs(1),
        _s32(0), _gs(2),
        _s32(0),
    ])
    body_close = _func_body([], code_close)

    code_sec = _section(
        10,
        _vec([
            body_abi,
            body_alloc,
            body_free,
            body_dispatch,
            body_close,
            body_declen,
            body_writedec,
            body_writehex,
        ]),
    )
    return WASM_MAGIC_VERSION + type_sec + func_sec + mem_sec + global_sec + export_sec + code_sec


def main() -> int:
    wasm = build_typecheck_wasm()
    sha = hashlib.sha256(wasm).hexdigest()
    if len(sys.argv) > 1:
        out = Path(sys.argv[1])
        out.parent.mkdir(parents=True, exist_ok=True)
        out.write_bytes(wasm)
    print(f"TypeCheck wasm: {len(wasm)} bytes, sha256={sha}")
    for op in (OP_UPPER, OP_REVERSE, OP_STATS):
        print(f"  op={op}: {expected_transform(op, TYPECHECK_INPUT_BYTES).decode('ascii')}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
