"""Offline verification tests for TypeCheck 1.0 Wasm module, sim host flow, and C11 core."""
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

from examples.TypeCheck.typecheck_wasm import (
    ABI_VERSION_V10,
    INITIAL_PAGES,
    MAX_PAGES,
    OP_REVERSE,
    OP_STATS,
    OP_UPPER,
    TYPECHECK_INPUT_BYTES,
    build_typecheck_wasm,
    expected_transform,
)
from tests.hybrid.sim_host import (
    DEFAULT_JSC_PATH,
    ERR_STALE_REV,
    ERR_UNAPPROVED,
    EVT_JOB_REPLY,
    EVT_OPEN_READY,
    GuestMemory,
    MAX_CHUNK_BYTES,
    OP_CLOSE,
    OP_OPEN_BEGIN,
    OP_OPEN_CHUNK,
    OP_OPEN_COMMIT,
    OP_POLL,
    OP_RENDER_TILE,
    OP_SUBMIT,
    REPLY_ERR_TAG,
    REPLY_OK_TAG,
    SimulatedHybridHost,
    encode_frame,
)
from tools.hybrid.manifest import HybridManifest, canonical_package_digest, encode_manifest

JSC_PATH = Path("/System/Library/Frameworks/JavaScriptCore.framework/Versions/A/Helpers/jsc")
EXPECTED_EXPORTS = [
    "memory",
    "sh_abi_version",
    "sh_alloc",
    "sh_close",
    "sh_dispatch",
    "sh_free",
]


def _uleb(buf: bytes, pos: int) -> tuple[int, int]:
    val = 0
    shift = 0
    while True:
        b = buf[pos]
        pos += 1
        val |= (b & 0x7F) << shift
        if not (b & 0x80):
            return val, pos
        shift += 7


def _parse_wasm_mem_and_start(wasm: bytes) -> tuple[int, int | None, bool]:
    pos = 8
    mem_limits: tuple[int, int | None] | None = None
    has_start = False
    while pos < len(wasm):
        sec_id = wasm[pos]
        pos += 1
        sec_len, pos = _uleb(wasm, pos)
        end = pos + sec_len
        if sec_id == 5:
            cnt, p = _uleb(wasm, pos)
            assert cnt == 1
            flags, p = _uleb(wasm, p)
            mn, p = _uleb(wasm, p)
            mx = None
            if flags & 1:
                mx, p = _uleb(wasm, p)
            mem_limits = (mn, mx)
        elif sec_id == 8:
            has_start = True
        pos = end
    if mem_limits is None:
        raise AssertionError("No memory section found")
    return mem_limits[0], mem_limits[1], has_start


class TypeCheckTests(unittest.TestCase):
    def test_no_forbidden_graphics_tokens_in_typecheck(self) -> None:
        banned = ("GWorld", "CopyBits", "sh_render_tile", "VIEWPORT_OPEN")
        tc_dir = ROOT / "examples" / "TypeCheck"
        for path in sorted(tc_dir.rglob("*")):
            if not path.is_file():
                continue
            text = path.read_text(encoding="utf-8")
            for tok in banned:
                self.assertNotIn(tok, text, f"Forbidden token {tok!r} found in {path}")

    @unittest.skipUnless(DEFAULT_JSC_PATH.is_file(), "macOS JavaScriptCore jsc not available")
    def test_wasm_module_via_jsc(self) -> None:
        self.assertTrue(JSC_PATH.is_file(), f"Missing jsc at {JSC_PATH}")
        wasm = build_typecheck_wasm()
        self.assertEqual(wasm, build_typecheck_wasm(), "Wasm builder must be deterministic")
        mn, mx, has_start = _parse_wasm_mem_and_start(wasm)
        self.assertEqual((mn, mx), (INITIAL_PAGES, MAX_PAGES))
        self.assertFalse(has_start, "Start section is forbidden")

        cases = [
            TYPECHECK_INPUT_BYTES,
            b"",
            b"   \t\n  ",
            b"aZ09!@#",
            b"one   two\tthree\nfour\r\nAEIOUaeiou",
        ]
        expected_table = []
        for data in cases:
            expected_table.append({
                "inHex": data.hex(),
                "op1Hex": expected_transform(OP_UPPER, data).hex(),
                "op2Hex": expected_transform(OP_REVERSE, data).hex(),
                "op3Hex": expected_transform(OP_STATS, data).hex(),
            })

        with tempfile.TemporaryDirectory(prefix="ss-tc-jsc-") as tmp:
            wasm_path = Path(tmp) / "typecheck.wasm"
            js_path = Path(tmp) / "check.js"
            wasm_path.write_bytes(wasm)
            js_path.write_text(
                f"""
const buf = readFile({str(wasm_path)!r}, "binary");
const mod = new WebAssembly.Module(buf);
const imports = WebAssembly.Module.imports(mod);
const exportsList = WebAssembly.Module.exports(mod).map((e) => e.name).sort();
const hasStart = WebAssembly.Module.customSections(mod, "start").length > 0;
if (imports.length !== 0) throw new Error("IMPORTS:" + imports.length);
if (JSON.stringify(exportsList) !== JSON.stringify({json.dumps(EXPECTED_EXPORTS)})) {{
  throw new Error("EXPORTS:" + JSON.stringify(exportsList));
}}
if (exportsList.indexOf("sh_render_tile") !== -1) throw new Error("FOUND_RENDER_TILE");

const inst = new WebAssembly.Instance(mod, {{}});
const ex = inst.exports;
if (ex.sh_abi_version() !== {ABI_VERSION_V10}) throw new Error("BAD_ABI:" + ex.sh_abi_version());
if (ex.memory.buffer.byteLength !== {INITIAL_PAGES * 65536}) throw new Error("BAD_INIT_MEM");

// Bounds / allocator checks
if (ex.sh_alloc(0) !== 0) throw new Error("ALLOC_ZERO");
if (ex.sh_alloc(-1) !== 0) throw new Error("ALLOC_NEG");
if (ex.sh_alloc(2 * 1024 * 1024) !== 0) throw new Error("ALLOC_BIG");

const respPtr = ex.sh_alloc(128);
if (ex.sh_dispatch(1, 99, 0, 0, respPtr, 128) !== -2) throw new Error("UNKNOWN_OP");
if (ex.sh_dispatch(1, 1, 0, 10, respPtr, 128) !== -3) throw new Error("NULL_REQ_PTR");
if (ex.sh_dispatch(1, 1, 0, 0, 0, 128) !== -3) throw new Error("NULL_RESP_PTR");
if (ex.sh_dispatch(1, 1, 0, 0, respPtr, -1) !== -3) throw new Error("NEG_RESP_CAP");
if (ex.sh_dispatch(1, 1, 0x7fffff00, 512, respPtr, 128) !== -3) throw new Error("OOB_REQ");
if (ex.sh_dispatch(1, 1, 0, 0, 0x7fffff00, 512) !== -3) throw new Error("OOB_RESP");
ex.sh_free(respPtr, 128);

function fromHex(h) {{
  const out = new Uint8Array(h.length / 2);
  for (let i = 0; i < out.length; i++) out[i] = parseInt(h.substr(i * 2, 2), 16);
  return out;
}}
function toHex(u8) {{
  let s = "";
  for (let i = 0; i < u8.length; i++) s += u8[i].toString(16).padStart(2, "0");
  return s;
}}

const cases = {json.dumps(expected_table)};
for (let c = 0; c < cases.length; c++) {{
  const tc = cases[c];
  const inp = fromHex(tc.inHex);
  const reqPtr = inp.length > 0 ? ex.sh_alloc(inp.length) : 0;
  if (inp.length > 0) new Uint8Array(ex.memory.buffer, reqPtr, inp.length).set(inp);

  for (let op = 1; op <= 3; op++) {{
    const wantHex = tc["op" + op + "Hex"];
    const wantLen = wantHex.length / 2;
    const cap = wantLen > 0 ? wantLen : 1;
    const outPtr = ex.sh_alloc(cap);
    const rc = ex.sh_dispatch(1, op, reqPtr, inp.length, outPtr, wantLen);
    if (rc !== wantLen) throw new Error("LEN_MISMATCH c=" + c + " op=" + op + " rc=" + rc + " want=" + wantLen);
    const gotHex = wantLen > 0 ? toHex(new Uint8Array(ex.memory.buffer, outPtr, rc)) : "";
    if (gotHex !== wantHex) throw new Error("OUT_MISMATCH c=" + c + " op=" + op + " got=" + gotHex + " want=" + wantHex);
    if (wantLen > 0) {{
      const rcSmall = ex.sh_dispatch(1, op, reqPtr, inp.length, outPtr, wantLen - 1);
      if (rcSmall !== -5) throw new Error("TOO_SMALL c=" + c + " op=" + op + " rc=" + rcSmall);
    }}
    ex.sh_free(outPtr, cap);
  }}
  if (reqPtr !== 0) ex.sh_free(reqPtr, inp.length);
  if (ex.sh_close(1) !== 0) throw new Error("CLOSE_FAILED");
}}
print("TYPECHECK_JSC_OK:" + exportsList.length);
""",
                encoding="utf-8",
            )
            proc = subprocess.run([str(JSC_PATH), str(js_path)], capture_output=True, text=True)
            self.assertEqual(proc.returncode, 0, msg=f"stdout={proc.stdout}\nstderr={proc.stderr}")
            self.assertIn("TYPECHECK_JSC_OK:6", proc.stdout)

    @unittest.skipUnless(DEFAULT_JSC_PATH.is_file(), "macOS JavaScriptCore jsc not available")
    def test_wasm_end_to_end_via_sim_host_v10(self) -> None:
        wasm = build_typecheck_wasm()
        pef = b"Joy!peffpwpc" + b"\x11" * 1024
        m = HybridManifest(
            pef_length=len(pef),
            payload_offset=(len(pef) + 7) & ~7,
            payload_length=len(wasm),
            pef_sha256=hashlib.sha256(pef).digest(),
            payload_sha256=hashlib.sha256(wasm).digest(),
            package_id="dev.sheepstation.typecheck",
            app_version="1.0.0",
            optional_features=0,
        )
        m_bytes = encode_manifest(m)
        digest = canonical_package_digest(m_bytes)

        host = SimulatedHybridHost(boot_epoch=3, proto_major=1, proto_minor=0, allow_tiles=False, jsc_timeout_s=0.5)
        mem = GuestMemory(size=256 * 1024)
        try:
            host.set_approval(digest, "approved", allow_tiles=False)
            mem.write(mem.base, m_bytes)
            ob = host.handle(
                encode_frame(
                    OP_OPEN_BEGIN, proto_major=1, proto_minor=0, boot_epoch=3, request_id=1,
                    payload=struct.pack(">IIII", mem.base, len(m_bytes), len(pef), len(wasm)),
                ),
                mem,
            )
            self.assertEqual(ob[0], REPLY_OK_TAG)
            sid, sgen = ob[1], ob[2]

            req_id = 2
            for flag, data in ((0, pef), (1, wasm)):
                off = 0
                while off < len(data):
                    chunk = data[off : off + MAX_CHUNK_BYTES]
                    mem.write(mem.base + 1024, chunk)
                    r = host.handle(
                        encode_frame(
                            OP_OPEN_CHUNK, proto_major=1, proto_minor=0, flags=flag, boot_epoch=3, session_id=sid,
                            session_gen=sgen, request_id=req_id,
                            payload=struct.pack(">III", off, mem.base + 1024, len(chunk)),
                        ),
                        mem,
                    )
                    self.assertEqual(r[0], REPLY_OK_TAG)
                    off += len(chunk)
                    req_id += 1

            cm = host.handle(
                encode_frame(OP_OPEN_COMMIT, proto_major=1, proto_minor=0, boot_epoch=3, session_id=sid, session_gen=sgen, request_id=req_id),
                mem,
            )
            self.assertEqual(cm[0], REPLY_OK_TAG)
            req_id += 1

            out_addr = mem.base + 4096
            ready = host.handle(
                encode_frame(
                    OP_POLL, proto_major=1, proto_minor=0, boot_epoch=3, session_id=sid, session_gen=sgen,
                    request_id=req_id, payload=struct.pack(">II", out_addr, 256),
                ),
                mem,
            )
            self.assertEqual(ready, (REPLY_OK_TAG | EVT_OPEN_READY, sid, 0x00010000, 0))
            req_id += 1

            req_addr = mem.base + 2048
            mem.write(req_addr, TYPECHECK_INPUT_BYTES)
            doc_rev = 0
            for op in (OP_UPPER, OP_REVERSE, OP_STATS):
                sub = host.handle(
                    encode_frame(
                        OP_SUBMIT, proto_major=1, proto_minor=0, boot_epoch=3, session_id=sid, session_gen=sgen,
                        request_id=req_id, doc_handle=1, expected_rev=doc_rev,
                        payload=struct.pack(">III", op, req_addr, len(TYPECHECK_INPUT_BYTES)),
                    ),
                    mem,
                )
                self.assertEqual(sub[0], REPLY_OK_TAG)
                ev = host.handle(
                    encode_frame(
                        OP_POLL, proto_major=1, proto_minor=0, boot_epoch=3, session_id=sid, session_gen=sgen,
                        request_id=req_id + 1, payload=struct.pack(">II", out_addr, 256),
                    ),
                    mem,
                )
                doc_rev += 1
                want = expected_transform(op, TYPECHECK_INPUT_BYTES)
                self.assertEqual(ev, (REPLY_OK_TAG | EVT_JOB_REPLY, req_id, doc_rev, len(want)))
                self.assertEqual(mem.read(out_addr, len(want)), want)
                req_id += 2

            stale = host.handle(
                encode_frame(
                    OP_SUBMIT, proto_major=1, proto_minor=0, boot_epoch=3, session_id=sid, session_gen=sgen,
                    request_id=req_id, doc_handle=1, expected_rev=doc_rev + 1,
                    payload=struct.pack(">III", OP_UPPER, req_addr, len(TYPECHECK_INPUT_BYTES)),
                ),
                mem,
            )
            self.assertEqual(stale, (REPLY_ERR_TAG | ERR_STALE_REV, doc_rev, 0, 0))
            req_id += 1

            deny = host.handle(
                encode_frame(
                    OP_RENDER_TILE, proto_major=1, proto_minor=0, boot_epoch=3, session_id=sid, session_gen=sgen,
                    viewport_gen=1, request_id=req_id,
                    payload=struct.pack(">iiHH", 0, 0, 4, 4),
                ),
                mem,
            )
            self.assertEqual(deny[0], REPLY_ERR_TAG | ERR_UNAPPROVED)

            cl = host.handle(
                encode_frame(OP_CLOSE, proto_major=1, proto_minor=0, boot_epoch=3, session_id=sid, session_gen=sgen, request_id=req_id + 1),
                mem,
            )
            self.assertEqual(cl[0], REPLY_OK_TAG)
        finally:
            host.close()

    def test_typecheck_core_c11(self) -> None:
        c_test = r"""
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "typecheck_core.h"

typedef struct {
    tc_session *session;
    int absent;
    int trap_calls;
    int open_ready_pending;
    int reply_pending;
    uint32_t pending_op;
    uint32_t pending_req;
    uint32_t doc_rev;
    uint32_t fork_pos;
    uint8_t fork_data[1200];
    uint32_t fork_len;
    uint8_t manifest[SH_MANIFEST_LEN];
    uint32_t ticks;
} fake_env;

static int fake_gestalt(void *user, uint32_t sel, uint32_t *out) {
    fake_env *e = (fake_env *)user;
    if (e->absent) return -5551;
    if (sel == SH_GESTALT_PROTO) { *out = SH_GESTALT_PROTO_VAL; return 0; }
    if (sel == SH_GESTALT_CAPS)  { *out = SH_GESTALT_CAPS_VAL;  return 0; }
    if (sel == SH_GESTALT_CHECK) { *out = SH_GESTALT_CHECK_VAL; return 0; }
    return -5551;
}
static int fake_read_manifest(void *user, uint8_t out_buf[SH_MANIFEST_LEN]) {
    memcpy(out_buf, ((fake_env *)user)->manifest, SH_MANIFEST_LEN);
    return 0;
}
static int fake_open_fork(void *user, uint32_t *out_eof) {
    fake_env *e = (fake_env *)user;
    e->fork_pos = 0;
    *out_eof = e->fork_len;
    return 0;
}
static int fake_seek_fork(void *user, uint32_t off) {
    fake_env *e = (fake_env *)user;
    if (off > e->fork_len) return -1;
    e->fork_pos = off;
    return 0;
}
static int fake_read_fork(void *user, uint8_t *dst, uint32_t want, uint32_t *out_got) {
    fake_env *e = (fake_env *)user;
    if (e->fork_pos + want > e->fork_len) return -1;
    memcpy(dst, e->fork_data + e->fork_pos, want);
    e->fork_pos += want;
    *out_got = want;
    return 0;
}
static void fake_close_fork(void *user) { (void)user; }
static uint32_t fake_ticks(void *user) { return ((fake_env *)user)->ticks++; }

static int fake_trap(void *user, const uint8_t *pstr, uint32_t regs[4]) {
    fake_env *e = (fake_env *)user;
    SheepHybridFrameHeader hdr;
    SheepHybridFrameStatus st;
    e->trap_calls++;
    st = SheepHybridValidateFrame(
        pstr + 1, pstr[0],
        (SheepHybridReadBE16(pstr + 19) == SH_OP_HELLO) ? 5u : 5u,
        &hdr);
    assert(st == SH_FRAME_VALID);
    regs[0] = SH_REPLY_OK_TAG;
    regs[1] = regs[2] = regs[3] = 0;
    if (hdr.op == SH_OP_HELLO) {
        regs[0] = SH_REPLY_OK_TAG | SH_CAPS_V10;
        regs[1] = 0x00010000u;
        regs[2] = 0x00000005u;
        regs[3] = SH_MAX_CHUNK;
        return 1;
    }
    if (hdr.op == SH_OP_OPEN_BEGIN) {
        regs[1] = 11u;
        regs[2] = 22u;
        regs[3] = SH_MAX_CHUNK;
        return 1;
    }
    if (hdr.op == SH_OP_OPEN_CHUNK) {
        return 1;
    }
    if (hdr.op == SH_OP_OPEN_COMMIT) {
        e->doc_rev = 0u;
        e->open_ready_pending = 1;
        return 1;
    }
    if (hdr.op == SH_OP_SUBMIT) {
        assert(hdr.doc_handle == TC_DOC_HANDLE);
        if (hdr.expected_rev != 0u && hdr.expected_rev != e->doc_rev) {
            regs[0] = SH_REPLY_ERR_TAG | SH_ERR_STALE_REV;
            regs[1] = e->doc_rev;
            return 1;
        }
        e->pending_op = SheepHybridReadBE32(pstr + 55);
        e->pending_req = hdr.request_id;
        e->reply_pending = 1;
        regs[1] = hdr.request_id;
        return 1;
    }
    if (hdr.op == SH_OP_POLL) {
        if (e->open_ready_pending) {
            e->open_ready_pending = 0;
            regs[0] = SH_REPLY_OK_TAG | SH_EVT_OPEN_READY;
            regs[1] = 11u;
            regs[2] = 0x00010000u;
            regs[3] = 0u;
            return 1;
        }
        if (e->reply_pending) {
            char *dst = (char *)e->session->hybrid.chunk_buf;
            size_t n = tc_ref_transform(
                e->pending_op, (const uint8_t *)TC_INPUT_TEXT, TC_INPUT_LEN, dst, TC_OUT_LINE_CAP);
            e->reply_pending = 0;
            e->doc_rev++;
            regs[0] = SH_REPLY_OK_TAG | SH_EVT_JOB_REPLY;
            regs[1] = e->pending_req;
            regs[2] = e->doc_rev;
            regs[3] = (uint32_t)n;
            return 1;
        }
        regs[0] = SH_REPLY_ERR_TAG | SH_ERR_NO_DATA;
        return 1;
    }
    if (hdr.op == SH_OP_CLOSE) {
        return 1;
    }
    return 0;
}

static void build_fake_package(fake_env *e) {
    uint32_t pef_len = 101u;
    uint32_t pay_off = 104u;
    uint32_t pay_len = 64u;
    SheepHybridSha256Ctx ctx;
    uint8_t pef_sha[32], pay_sha[32];

    memset(e->fork_data, 0, sizeof(e->fork_data));
    memcpy(e->fork_data, "Joy!peffpwpc", 12);
    memset(e->fork_data + 12, 0x55, pef_len - 12);
    memcpy(e->fork_data + pay_off, "\x00asm\x01\x00\x00\x00", 8);
    memset(e->fork_data + pay_off + 8, 0x33, pay_len - 8);
    e->fork_len = pay_off + pay_len;

    SheepHybridSha256Init(&ctx);
    SheepHybridSha256Update(&ctx, e->fork_data, pef_len);
    SheepHybridSha256Final(&ctx, pef_sha);

    SheepHybridSha256Init(&ctx);
    SheepHybridSha256Update(&ctx, e->fork_data + pay_off, pay_len);
    SheepHybridSha256Final(&ctx, pay_sha);

    memset(e->manifest, 0, SH_MANIFEST_LEN);
    memcpy(e->manifest, "SHM1", 4);
    SheepHybridWriteBE16(e->manifest + 4, 1u);
    SheepHybridWriteBE16(e->manifest + 6, 0u);
    SheepHybridWriteBE16(e->manifest + 8, SH_MANIFEST_LEN);
    SheepHybridWriteBE16(e->manifest + 16, 1u);
    SheepHybridWriteBE16(e->manifest + 18, 0u);
    SheepHybridWriteBE16(e->manifest + 20, 1u);
    SheepHybridWriteBE16(e->manifest + 22, 0u);
    SheepHybridWriteBE16(e->manifest + 24, 1u);
    SheepHybridWriteBE16(e->manifest + 26, 0u);
    SheepHybridWriteBE32(e->manifest + 32, pef_len);
    SheepHybridWriteBE32(e->manifest + 36, pay_off);
    SheepHybridWriteBE32(e->manifest + 40, pay_len);
    SheepHybridWriteBE32(e->manifest + 44, 16u);
    SheepHybridWriteBE32(e->manifest + 48, 30000u);
    memcpy(e->manifest + 52, pef_sha, 32);
    memcpy(e->manifest + 84, pay_sha, 32);
    memcpy(e->manifest + 116, "dev.sheepstation.typecheck", 26);
    memcpy(e->manifest + 180, "1.0.0", 5);
}

int main(void) {
    static tc_session s;
    fake_env env;
    SheepHybridTransport tr;
    SheepHybridManifest m;
    char ref[TC_OUT_LINE_CAP];
    int steps;

    assert(SheepHybridSelftestDiscoveryGate() == 1);
    memset(&env, 0, sizeof(env));
    env.session = &s;
    build_fake_package(&env);
    assert(SheepHybridParseManifest(env.manifest, SH_MANIFEST_LEN, &m) == 0);
    assert(m.format_major == 1 && m.format_minor == 0 && m.module_abi_major == 1 && m.module_abi_minor == 0 && m.optional_features == 0);

    /* Reject legacy 0.4 manifest. */
    env.manifest[5] = 0;
    env.manifest[7] = 4;
    assert(SheepHybridParseManifest(env.manifest, SH_MANIFEST_LEN, &m) != 0);
    env.manifest[5] = 1;
    env.manifest[7] = 0;

    tr.user = &env;
    tr.gestalt = fake_gestalt;
    tr.trap = fake_trap;
    tr.read_manifest = fake_read_manifest;
    tr.open_fork = fake_open_fork;
    tr.seek_fork = fake_seek_fork;
    tr.read_fork = fake_read_fork;
    tr.close_fork = fake_close_fork;
    tr.ticks = fake_ticks;

    /* 1. Absent fallback MUST NOT invoke trap. */
    env.absent = 1;
    memset(&s, 0, sizeof(s));
    tc_session_reset(&s, &tr);
    assert(s.state == TC_ST_DONE && s.overall_ok == 0);
    assert(strcmp(s.overall_str, "ABSENT") == 0);
    assert(env.trap_calls == 0);

    /* 2. Manifest with optional_features=1 is rejected by TypeCheck (allows 0 only). */
    env.absent = 0;
    env.manifest[15] = 1;
    tc_session_reset(&s, &tr);
    assert(s.state == TC_ST_DONE && s.overall_ok == 0);
    assert(strcmp(s.overall_str, "MALFORMED") == 0);
    env.manifest[15] = 0;

    /* 3. Full 0.4 session succeeds across all 3 ops (doc_rev 0 -> 1 -> 2 -> 3). */
    tc_session_reset(&s, &tr);
    for (steps = 0; steps < 64 && s.state != TC_ST_DONE; steps++) {
        (void)tc_session_step(&s, &tr);
    }
    assert(s.state == TC_ST_DONE && s.overall_ok == 1);
    assert(strcmp(s.overall_str, "PASS") == 0);
    assert(s.doc_rev == 3u && env.doc_rev == 3u);
    assert(s.op_ok[0] && s.op_ok[1] && s.op_ok[2]);
    tc_ref_transform(1u, (const uint8_t *)TC_INPUT_TEXT, TC_INPUT_LEN, ref, sizeof(ref));
    assert(strcmp(s.op_out[0], ref) == 0);
    tc_ref_transform(2u, (const uint8_t *)TC_INPUT_TEXT, TC_INPUT_LEN, ref, sizeof(ref));
    assert(strcmp(s.op_out[1], ref) == 0);
    tc_ref_transform(3u, (const uint8_t *)TC_INPUT_TEXT, TC_INPUT_LEN, ref, sizeof(ref));
    assert(strcmp(s.op_out[2], ref) == 0);

    /* 4. Stale expected_rev surfaces as STALE_REV failure. */
    tc_session_reset(&s, &tr);
    for (steps = 0; steps < 64 && s.state != TC_ST_SUBMIT; steps++) {
        (void)tc_session_step(&s, &tr);
    }
    assert(s.state == TC_ST_SUBMIT);
    s.doc_rev = 7u;
    (void)tc_session_step(&s, &tr);
    assert(s.state == TC_ST_DONE && s.overall_ok == 0);
    assert(strcmp(s.overall_str, "STALE_REV") == 0);

    /* 5. Re-run resets doc_rev to 0 and passes cleanly again. */
    tc_session_reset(&s, &tr);
    for (steps = 0; steps < 64 && s.state != TC_ST_DONE; steps++) {
        (void)tc_session_step(&s, &tr);
    }
    assert(s.state == TC_ST_DONE && s.overall_ok == 1 && s.doc_rev == 3u);

    /* 6. Cycle wraps 0 -> 1 -> 2 -> 0. */
    assert(s.selected_op_idx == 0u);
    tc_session_cycle(&s); assert(s.selected_op_idx == 1u);
    tc_session_cycle(&s); assert(s.selected_op_idx == 2u);
    tc_session_cycle(&s); assert(s.selected_op_idx == 0u);

    printf("TYPECHECK_CORE_C11_OK\n");
    return 0;
}
"""
        with tempfile.TemporaryDirectory(prefix="ss-tc-c11-") as tmp:
            src = Path(tmp) / "test_tc_core.c"
            exe = Path(tmp) / "test_tc_core"
            src.write_text(c_test, encoding="utf-8")
            comp = subprocess.run(
                [
                    "cc", "-std=c11", "-Wall", "-Wextra", "-Werror",
                    "-DSH_ENABLE_HOST_VALIDATION",
                    f"-I{ROOT / 'examples' / 'TypeCheck'}",
                    f"-I{ROOT / 'kit' / 'SheepHybrid'}",
                    str(ROOT / "kit" / "SheepHybrid" / "SheepHybrid.c"),
                    str(ROOT / "examples" / "TypeCheck" / "typecheck_core.c"),
                    str(src),
                    "-o", str(exe),
                ],
                capture_output=True, text=True,
            )
            self.assertEqual(comp.returncode, 0, msg=comp.stderr)
            run = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, msg=f"stdout={run.stdout}\nstderr={run.stderr}")
            self.assertIn("TYPECHECK_CORE_C11_OK", run.stdout)


if __name__ == "__main__":
    unittest.main(verbosity=2)
