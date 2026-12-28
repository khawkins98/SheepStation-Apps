"""Tests for ToneCheck 1.0 Wasm modules (v1/v2) and host-compiled tonecheck_core.c."""
from __future__ import annotations

import hashlib
import json
from pathlib import Path
import subprocess
import tempfile
import unittest

from examples.ToneCheck.tonecheck_wasm import (
    ABI_VERSION_V10,
    DEFAULT_JSC_PATH,
    MEM_INITIAL_PAGES,
    MEM_MAX_PAGES,
    build_tonecheck_wasm,
    fnv1a32,
)

ROOT = Path(__file__).resolve().parents[2]
EXPECTED_EXPORTS = [
    "memory",
    "sh_abi_version",
    "sh_alloc",
    "sh_close",
    "sh_dispatch",
    "sh_free",
    "sh_render_tile",
]


def _read_uleb(buf: bytes, pos: int) -> tuple[int, int]:
    shift = 0
    val = 0
    while True:
        b = buf[pos]
        pos += 1
        val |= (b & 0x7F) << shift
        if (b & 0x80) == 0:
            return val, pos
        shift += 7


def _parse_wasm_sections(wasm: bytes) -> list[tuple[int, bytes]]:
    assert wasm[:8] == b"\x00asm\x01\x00\x00\x00"
    pos = 8
    sections = []
    while pos < len(wasm):
        sec_id = wasm[pos]
        pos += 1
        sec_len, pos = _read_uleb(wasm, pos)
        sections.append((sec_id, wasm[pos : pos + sec_len]))
        pos += sec_len
    return sections


def _parse_memory_limits(mem_sec: bytes) -> tuple[int, int | None]:
    count, pos = _read_uleb(mem_sec, 0)
    assert count == 1
    flags = mem_sec[pos]
    pos += 1
    initial, pos = _read_uleb(mem_sec, pos)
    maximum = None
    if flags & 1:
        maximum, pos = _read_uleb(mem_sec, pos)
    return initial, maximum


class TestToneCheckWasm(unittest.TestCase):
    def test_binary_structure_and_determinism(self) -> None:
        v1a = build_tonecheck_wasm("v1")
        v1b = build_tonecheck_wasm("v1")
        v2 = build_tonecheck_wasm("v2")
        self.assertEqual(v1a, v1b)
        self.assertNotEqual(hashlib.sha256(v1a).hexdigest(), hashlib.sha256(v2).hexdigest())

        for variant, wasm in (("v1", v1a), ("v2", v2)):
            with self.subTest(variant=variant):
                sections = _parse_wasm_sections(wasm)
                sec_ids = [s[0] for s in sections]
                # Zero imports (sec 2) and no start section (sec 8).
                self.assertNotIn(2, sec_ids)
                self.assertNotIn(8, sec_ids)
                mem_sec = dict(sections)[5]
                initial, maximum = _parse_memory_limits(mem_sec)
                self.assertEqual(initial, MEM_INITIAL_PAGES)
                self.assertEqual(maximum, MEM_MAX_PAGES)

    @unittest.skipUnless(DEFAULT_JSC_PATH.is_file(), "macOS JavaScriptCore jsc not available")
    def test_jsc_contract_tiles_and_bounds(self) -> None:
        with tempfile.TemporaryDirectory(prefix="tc-wasm-test-") as td:
            td_path = Path(td)
            p1 = td_path / "v1.wasm"
            p2 = td_path / "v2.wasm"
            p1.write_bytes(build_tonecheck_wasm("v1"))
            p2.write_bytes(build_tonecheck_wasm("v2"))

            js = f"""
function runOne(path, expectedVariant) {{
  const buf = readFile(path, "binary");
  const mod = new WebAssembly.Module(buf);
  const imports = WebAssembly.Module.imports(mod);
  const exportsList = WebAssembly.Module.exports(mod).map(e => e.name).sort();
  const inst = new WebAssembly.Instance(mod, {{}});
  const ex = inst.exports;

  const abi = ex.sh_abi_version();
  const initMemBytes = ex.memory.buffer.byteLength;

  // Allocation & LIFO free inside initial 8 pages (512 KiB).
  const badZero = ex.sh_alloc(0);
  const badNeg = ex.sh_alloc(-16);
  const badHuge = ex.sh_alloc(1024 * 1024);
  const tmpPtr = ex.sh_alloc(64);
  ex.sh_free(tmpPtr, 64);
  const reqPtr = ex.sh_alloc(16);
  const respPtr = ex.sh_alloc(16);
  const tilePtr = ex.sh_alloc(256 * 256 * 4);
  const mem = new Uint8Array(ex.memory.buffer);
  const grew = ex.memory.buffer.byteLength !== initMemBytes;

  // Bounds rejections.
  const rejBadOp = ex.sh_dispatch(1, 99, reqPtr, 1, respPtr, 8);
  const rejSmallResp = ex.sh_dispatch(1, 1, reqPtr, 1, respPtr, 4);
  mem[reqPtr] = 5;
  const rejBadTone = ex.sh_dispatch(1, 1, reqPtr, 1, respPtr, 8);
  const rejW0 = ex.sh_render_tile(1, 0, 0, 0, 16, tilePtr, 256 * 256 * 4);
  const rejW257 = ex.sh_render_tile(1, 0, 0, 257, 16, tilePtr, 256 * 256 * 4);
  const rejH0 = ex.sh_render_tile(1, 0, 0, 16, 0, tilePtr, 256 * 256 * 4);
  const rejH257 = ex.sh_render_tile(1, 0, 0, 16, 257, tilePtr, 256 * 256 * 4);
  const rejCap = ex.sh_render_tile(1, 0, 0, 16, 16, tilePtr, 16 * 16 * 4 - 1);
  const rejPtr0 = ex.sh_render_tile(1, 0, 0, 16, 16, 0, 16 * 16 * 4);

  // Test all tone levels 0..4 and verify FNV-1a parity between dispatch and rendered tile.
  const tones = [];
  let tileT2 = null;
  for (let t = 0; t <= 4; t++) {{
    mem[reqPtr] = t;
    const drc = ex.sh_dispatch(1, 1, reqPtr, 1, respPtr, 8);
    const resp = Array.from(mem.subarray(respPtr, respPtr + 8));
    const rrc = ex.sh_render_tile(1, 0, 0, 256, 256, tilePtr, 256 * 256 * 4);
    const tile = mem.subarray(tilePtr, tilePtr + 256 * 256 * 4);
    let h = 0x811c9dc5 >>> 0;
    for (let i = 0; i < tile.length; i++) {{
      h ^= tile[i];
      h = Math.imul(h, 0x01000193) >>> 0;
    }}
    const respFnv = (((resp[4] << 24) >>> 0) | (resp[5] << 16) | (resp[6] << 8) | resp[7]) >>> 0;
    if (drc !== 8 || rrc !== 262144 || resp[0] !== expectedVariant || resp[1] !== t || resp[2] !== 0 || resp[3] !== 0 || respFnv !== h) {{
      throw new Error("Tone mismatch at " + t + " resp=" + JSON.stringify(resp) + " h=" + h.toString(16));
    }}
    tones.push({{ tone: t, fnv: h.toString(16).padStart(8, "0") }});
    if (t === 2) tileT2 = new Uint8Array(tile);
  }}

  // Sub-tile crop check at tone 2.
  mem[reqPtr] = 2;
  ex.sh_dispatch(1, 1, reqPtr, 1, respPtr, 8);
  const subRc = ex.sh_render_tile(1, 64, 48, 32, 24, tilePtr, 32 * 24 * 4);
  let subMatch = subRc === 32 * 24 * 4;
  for (let y = 0; y < 24 && subMatch; y++) {{
    for (let x = 0; x < 32 && subMatch; x++) {{
      const sOff = (y * 32 + x) * 4;
      const fOff = ((48 + y) * 256 + (64 + x)) * 4;
      for (let c = 0; c < 4; c++) {{
        if (mem[tilePtr + sOff + c] !== tileT2[fOff + c]) subMatch = false;
      }}
    }}
  }}

  // Compute average RGB & alpha integrity at tone 2.
  let rSum = 0, gSum = 0, bSum = 0, alphaOk = true;
  for (let i = 0; i < tileT2.length; i += 4) {{
    rSum += tileT2[i];
    gSum += tileT2[i + 1];
    bSum += tileT2[i + 2];
    if (tileT2[i + 3] !== 255) alphaOk = false;
  }}

  const closeRc = ex.sh_close(1);
  // After sh_close, sh_alloc should start back at 64.
  const resetPtr = ex.sh_alloc(8);

  return {{
    imports: imports.length,
    exportsList,
    abi,
    initMemBytes,
    grew,
    badZero, badNeg, badHuge,
    tmpReclaimed: (reqPtr === tmpPtr),
    rejBadOp, rejSmallResp, rejBadTone,
    rejW0, rejW257, rejH0, rejH257, rejCap, rejPtr0,
    tones,
    subMatch,
    alphaOk,
    avgR: rSum / 65536,
    avgG: gSum / 65536,
    avgB: bSum / 65536,
    closeRc,
    resetPtr,
    sample: Array.from(tileT2.subarray(0, 64))
  }};
}}

const v1 = runOne({str(p1)!r}, 1);
const v2 = runOne({str(p2)!r}, 2);
print(JSON.stringify({{ v1, v2 }}));
"""
            proc = subprocess.run([str(DEFAULT_JSC_PATH), "-e", js], capture_output=True, text=True, timeout=15.0)
            self.assertEqual(proc.returncode, 0, msg=proc.stderr or proc.stdout)
            data = json.loads(proc.stdout.strip().splitlines()[-1])

            for name in ("v1", "v2"):
                r = data[name]
                self.assertEqual(r["imports"], 0)
                self.assertEqual(r["exportsList"], EXPECTED_EXPORTS)
                self.assertEqual(r["abi"], ABI_VERSION_V10)
                self.assertEqual(r["initMemBytes"], MEM_INITIAL_PAGES * 65536)
                self.assertFalse(r["grew"])
                self.assertEqual(r["badZero"], 0)
                self.assertEqual(r["badNeg"], 0)
                self.assertEqual(r["badHuge"], 0)
                self.assertTrue(r["tmpReclaimed"])
                self.assertLess(r["rejBadOp"], 0)
                self.assertLess(r["rejSmallResp"], 0)
                self.assertLess(r["rejBadTone"], 0)
                self.assertLess(r["rejW0"], 0)
                self.assertLess(r["rejW257"], 0)
                self.assertLess(r["rejH0"], 0)
                self.assertLess(r["rejH257"], 0)
                self.assertLess(r["rejCap"], 0)
                self.assertLess(r["rejPtr0"], 0)
                self.assertTrue(r["subMatch"])
                self.assertTrue(r["alphaOk"])
                self.assertEqual(r["closeRc"], 0)
                self.assertEqual(r["resetPtr"], 64)
                # All 5 tone levels produce distinct checksums.
                fnvs = [t["fnv"] for t in r["tones"]]
                self.assertEqual(len(set(fnvs)), 5)

            # v1 is warm amber (R > G > B); v2 is cool cyan/cobalt (B > G > R).
            self.assertGreater(data["v1"]["avgR"], data["v1"]["avgG"])
            self.assertGreater(data["v1"]["avgG"], data["v1"]["avgB"])
            self.assertGreater(data["v2"]["avgB"], data["v2"]["avgG"])
            self.assertGreater(data["v2"]["avgG"], data["v2"]["avgR"])
            self.assertNotEqual(data["v1"]["tones"][2]["fnv"], data["v2"]["tones"][2]["fnv"])
            self.assertNotEqual(data["v1"]["sample"], data["v2"]["sample"])


class TestToneCheckCoreC(unittest.TestCase):
    def test_host_c11_unit_suite(self) -> None:
        core_c = ROOT / "examples/ToneCheck/tonecheck_core.c"
        core_inc = ROOT / "examples/ToneCheck"
        sh_c = ROOT / "kit/SheepHybrid/SheepHybrid.c"
        sh_inc = ROOT / "kit/SheepHybrid"
        test_src = r"""
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "tonecheck_core.h"

int main(void)
{
    tc_dispatch_reply drep;

    /* Dispatch reply decoder. */
    uint8_t dr[8] = {2, 3, 0, 0, 0xDE, 0xAD, 0xBE, 0xEF};
    assert(tc_decode_dispatch_reply(dr, 8, &drep) == 1);
    assert(drep.variant == 2 && drep.tone_level == 3 && drep.tile_fnv1a32 == 0xDEADBEEFu);
    assert(strcmp(tc_variant_label(1), "v1 WARM") == 0);
    assert(strcmp(tc_variant_label(2), "v2 COOL") == 0);
    dr[1] = 5;
    assert(tc_decode_dispatch_reply(dr, 8, &drep) == 0);
    assert(tc_decode_dispatch_reply(dr, 7, &drep) == 0);

    /* RGBA8 -> QuickDraw ARGB (0xFF, R, G, B) with padded rowBytes stride. */
    const uint8_t src_rgba[2 * 2 * 4] = {
        10, 20, 30, 255,   40, 50, 60, 128,
        70, 80, 90, 255,   100, 110, 120, 0
    };
    uint8_t dst_argb[2 * 12];
    memset(dst_argb, 0xAA, sizeof(dst_argb));
    tc_rgba8_to_qd_argb(src_rgba, dst_argb, 2u, 2u, 12u);
    assert(dst_argb[0] == 0xFF && dst_argb[1] == 10 && dst_argb[2] == 20 && dst_argb[3] == 30);
    assert(dst_argb[4] == 0xFF && dst_argb[5] == 40 && dst_argb[6] == 50 && dst_argb[7] == 60);
    assert(dst_argb[8] == 0xAA && dst_argb[9] == 0xAA);
    assert(dst_argb[12] == 0xFF && dst_argb[13] == 70 && dst_argb[14] == 80 && dst_argb[15] == 90);
    assert(dst_argb[16] == 0xFF && dst_argb[17] == 100 && dst_argb[18] == 110 && dst_argb[19] == 120);

    /* Tone cycle wrap. */
    assert(tc_next_tone_level(0) == 1);
    assert(tc_next_tone_level(3) == 4);
    assert(tc_next_tone_level(4) == 0);

    printf("tonecheck_core 1.0 tests: PASS\n");
    return 0;
}
"""
        with tempfile.TemporaryDirectory(prefix="tc-core-test-") as td:
            td_path = Path(td)
            src = td_path / "test_tc_core.c"
            exe = td_path / "test_tc_core"
            src.write_text(test_src, encoding="utf-8")
            subprocess.run(
                [
                    "cc", "-std=c11", "-Wall", "-Wextra", "-Werror",
                    f"-I{core_inc}", f"-I{sh_inc}",
                    str(sh_c), str(core_c), str(src),
                    "-o", str(exe),
                ],
                check=True,
            )
            proc = subprocess.run([str(exe)], capture_output=True, text=True, check=True)
            self.assertIn("PASS", proc.stdout)

    def test_fnv1a_matches_python_reference(self) -> None:
        self.assertEqual(fnv1a32(b"SHEEP-HYBRID-S1!"), 0xB7DE55B7)


if __name__ == "__main__":
    unittest.main()
