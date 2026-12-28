"""Scaffold a zero-C SheepHybridUI 1.0 WebAssembly application in pure Rust."""
from __future__ import annotations

import argparse
import json
from pathlib import Path
import re
import shutil
import sys

NAME_RE = re.compile(r"^[A-Za-z][A-Za-z0-9_]{1,23}$")
PACKAGE_ID_RE = re.compile(r"^[a-z0-9][a-z0-9._-]{0,63}$")
RESERVED_CREATORS = frozenset({
    "????",
    "MACS",
    "APPL",
    "unix",
    "toto",
    "ShHb",
    "ShHc",
    "ShHk",
    "ShHM",
    "SHSG",
    "cfrg",
})


def validate_name(name: str) -> str:
    if not NAME_RE.fullmatch(name):
        raise ValueError(
            f"Invalid --name {name!r}: must match ^[A-Za-z][A-Za-z0-9_]{{1,23}}$"
        )
    return name


def validate_package_id(package_id: str) -> str:
    if not PACKAGE_ID_RE.fullmatch(package_id) or ".." in package_id:
        raise ValueError(
            f"Invalid --package-id {package_id!r}: must match ^[a-z0-9][a-z0-9._-]{{0,63}}$ without '..'"
        )
    return package_id


def validate_creator(creator: str) -> str:
    if len(creator) != 4:
        raise ValueError(f"Invalid --creator {creator!r}: must be exactly 4 ASCII characters")
    for ch in creator:
        code = ord(ch)
        if code < 0x21 or code > 0x7E or ch in ('"', "\\", "`"):
            raise ValueError(
                f"Invalid --creator {creator!r}: must contain 4 safe printable non-whitespace ASCII characters"
            )
    if creator in RESERVED_CREATORS:
        raise ValueError(f"Invalid --creator {creator!r}: creator code is reserved")
    return creator


_SYSTEM_SYMLINK_DIRS = frozenset({Path("/var"), Path("/tmp"), Path("/etc")})


def validate_output_dir(out_raw: str | Path, *, force: bool) -> Path:
    raw_path = Path(out_raw)
    if ".." in raw_path.parts:
        raise ValueError(f"Refusing path traversal in --out: {out_raw!r}")
    abs_raw = raw_path if raw_path.is_absolute() else Path.cwd() / raw_path
    cur = Path(abs_raw.anchor) if abs_raw.anchor else Path("/")
    for part in abs_raw.parts[1:]:
        cur = cur / part
        if cur.is_symlink() and (cur == abs_raw or cur not in _SYSTEM_SYMLINK_DIRS):
            raise ValueError(f"Refusing symlink in --out path: {cur}")
    out_dir = abs_raw.resolve()
    if out_dir.exists():
        if not out_dir.is_dir():
            raise ValueError(f"--out exists and is not a directory: {out_dir}")
        has_entries = any(out_dir.iterdir())
        if has_entries and not force:
            raise ValueError(
                f"--out directory is non-empty ({out_dir}); pass --force to overwrite"
            )
    return out_dir


def _cargo_toml(crate_name: str) -> str:
    return f"""[package]
name = "{crate_name}"
version = "1.0.0"
edition = "2021"
license = "MIT"
publish = false

[lib]
crate-type = ["cdylib"]

[dependencies]

[profile.release]
opt-level = "z"
lto = true
codegen-units = 1
panic = "abort"
strip = true
"""


def _app_json(name: str, package_id: str, creator: str) -> str:
    return json.dumps(
        {
            "name": name,
            "package_id": package_id,
            "app_version": "1.0.0",
            "creator": creator,
            "ui_version": "1.0",
            "module_abi": "1.0",
            "optional_features": 1,
            "requested_mem_mib": 16,
            "requested_timeout_ms": 30000,
            "canvas_width": 512,
            "canvas_height": 384,
        },
        indent=2,
    ) + "\n"


def _lib_rs(name: str, package_id: str) -> str:
    template = r"""#![no_std]

//! __NAME__: Zero-dependency Hybrid ABI 1.0 + SheepHybridUI 1.0 starter module.

use core::cell::UnsafeCell;
use core::panic::PanicInfo;
use core::ptr;
use core::slice;

const ABI_VERSION: i32 = 0x0001_0000;

const OP_CAPS: i32 = 0x0001;
const OP_EXEC: i32 = 0x0003;
const OP_DOC_CLOSE: i32 = 0x0005;
const OP_THUMBNAIL: i32 = 0x0006;
const OP_OVERLAY: i32 = 0x0007;
const OP_UI_MANIFEST: i32 = 0x0008;
const OP_INSPECT: i32 = 0x0011;

const CANVAS_W: i32 = 512;
const CANVAS_H: i32 = 384;
const MAX_TILE_DIM: i32 = 256;

const ERR_BAD_ARGS: i32 = -1;
const ERR_BAD_OP: i32 = -2;
const ERR_BAD_REQ: i32 = -3;
const ERR_RESP_TOO_SMALL: i32 = -4;
const ERR_BAD_TILE: i32 = -5;

const ARENA_SIZE: usize = 1024 * 1024;
const MAX_BLOCKS: usize = 64;

#[panic_handler]
fn panic(_info: &PanicInfo) -> ! {
    loop {}
}

struct SyncCell<T>(UnsafeCell<T>);
unsafe impl<T> Sync for SyncCell<T> {}

impl<T> SyncCell<T> {
    const fn new(v: T) -> Self {
        Self(UnsafeCell::new(v))
    }
}

#[repr(C, align(16))]
struct Arena([u8; ARENA_SIZE]);

#[derive(Copy, Clone)]
struct Block {
    offset: usize,
    size: usize,
    req_len: usize,
    active: bool,
}

impl Block {
    const fn empty() -> Self {
        Self { offset: 0, size: 0, req_len: 0, active: false }
    }
}

struct Allocator {
    blocks: [Block; MAX_BLOCKS],
    count: usize,
    init: bool,
}

impl Allocator {
    const fn new() -> Self {
        Self { blocks: [Block::empty(); MAX_BLOCKS], count: 0, init: false }
    }

    fn ensure_init(&mut self) {
        if !self.init {
            self.blocks[0] = Block { offset: 0, size: ARENA_SIZE, req_len: 0, active: false };
            self.count = 1;
            self.init = true;
        }
    }

    fn reset(&mut self) {
        self.init = false;
        self.ensure_init();
    }

    fn alloc(&mut self, len: i32, base: usize) -> i32 {
        if len <= 0 {
            return 0;
        }
        let req = len as usize;
        if req > ARENA_SIZE {
            return 0;
        }
        let aligned = match req.checked_add(15) {
            Some(v) => v & !15usize,
            None => return 0,
        };
        if aligned > ARENA_SIZE {
            return 0;
        }
        self.ensure_init();
        for i in 0..self.count {
            if !self.blocks[i].active && self.blocks[i].size >= aligned {
                let off = self.blocks[i].offset;
                let rem = self.blocks[i].size - aligned;
                if rem > 0 && self.count < MAX_BLOCKS {
                    let mut j = self.count;
                    while j > i + 1 {
                        self.blocks[j] = self.blocks[j - 1];
                        j -= 1;
                    }
                    self.blocks[i + 1] = Block { offset: off + aligned, size: rem, req_len: 0, active: false };
                    self.count += 1;
                    self.blocks[i].size = aligned;
                }
                self.blocks[i].req_len = req;
                self.blocks[i].active = true;
                return match base.checked_add(off) {
                    Some(a) if a > 0 && a <= i32::MAX as usize => a as i32,
                    _ => {
                        self.blocks[i].active = false;
                        self.blocks[i].req_len = 0;
                        0
                    }
                };
            }
        }
        0
    }

    fn free(&mut self, ptr: i32, len: i32, base: usize) {
        if ptr <= 0 || len <= 0 {
            return;
        }
        self.ensure_init();
        let off = match (ptr as usize).checked_sub(base) {
            Some(o) if o < ARENA_SIZE && (o & 15) == 0 => o,
            _ => return,
        };
        let req = len as usize;
        let mut idx = usize::MAX;
        for i in 0..self.count {
            if self.blocks[i].active && self.blocks[i].offset == off && self.blocks[i].req_len == req {
                idx = i;
                break;
            }
        }
        if idx == usize::MAX {
            return;
        }
        self.blocks[idx].active = false;
        self.blocks[idx].req_len = 0;
        if idx + 1 < self.count && !self.blocks[idx + 1].active {
            self.blocks[idx].size += self.blocks[idx + 1].size;
            let mut j = idx + 1;
            while j + 1 < self.count {
                self.blocks[j] = self.blocks[j + 1];
                j += 1;
            }
            self.count -= 1;
        }
        if idx > 0 && !self.blocks[idx - 1].active {
            self.blocks[idx - 1].size += self.blocks[idx].size;
            let mut j = idx;
            while j + 1 < self.count {
                self.blocks[j] = self.blocks[j + 1];
                j += 1;
            }
            self.count -= 1;
        }
    }

    fn contains(&self, ptr: i32, len: usize, base: usize) -> bool {
        if ptr <= 0 {
            return false;
        }
        let off = match (ptr as usize).checked_sub(base) {
            Some(o) => o,
            None => return false,
        };
        matches!(off.checked_add(len), Some(end) if end <= ARENA_SIZE)
    }
}

struct AppState {
    rev: u32,
    dirty: bool,
    grid_enabled: bool,
    accent: u8,
}

impl AppState {
    const fn new() -> Self {
        Self { rev: 1, dirty: false, grid_enabled: true, accent: 0 }
    }

    fn reset(&mut self) {
        self.rev = self.rev.saturating_add(1).max(1);
        self.dirty = false;
        self.grid_enabled = true;
        self.accent = 0;
    }
}

static ARENA: SyncCell<Arena> = SyncCell::new(Arena([0u8; ARENA_SIZE]));
static ALLOC: SyncCell<Allocator> = SyncCell::new(Allocator::new());
static STATE: SyncCell<AppState> = SyncCell::new(AppState::new());

fn arena_base() -> usize {
    unsafe { (*ARENA.0.get()).0.as_ptr() as usize }
}

fn check_buf(ptr: i32, len: i32) -> Option<(*mut u8, usize)> {
    if len < 0 {
        return None;
    }
    let ulen = len as usize;
    if ulen == 0 {
        return Some((ptr::null_mut(), 0));
    }
    let alloc = unsafe { &*ALLOC.0.get() };
    if alloc.contains(ptr, ulen, arena_base()) {
        Some((ptr as usize as *mut u8, ulen))
    } else {
        None
    }
}

struct JsonBuf<'a> {
    buf: &'a mut [u8],
    len: usize,
    overflow: bool,
}

impl<'a> JsonBuf<'a> {
    fn new(buf: &'a mut [u8]) -> Self {
        Self { buf, len: 0, overflow: false }
    }
    fn push_raw(&mut self, s: &str) {
        let b = s.as_bytes();
        if self.len + b.len() <= self.buf.len() {
            self.buf[self.len..self.len + b.len()].copy_from_slice(b);
            self.len += b.len();
        } else {
            self.overflow = true;
        }
    }
    fn push_bool(&mut self, v: bool) {
        self.push_raw(if v { "true" } else { "false" });
    }
    fn push_u32(&mut self, mut v: u32) {
        if v == 0 {
            self.push_raw("0");
            return;
        }
        let mut tmp = [0u8; 10];
        let mut n = 0usize;
        while v > 0 {
            tmp[n] = b'0' + (v % 10) as u8;
            v /= 10;
            n += 1;
        }
        while n > 0 {
            n -= 1;
            if self.len < self.buf.len() {
                self.buf[self.len] = tmp[n];
                self.len += 1;
            } else {
                self.overflow = true;
            }
        }
    }
    fn finish(self) -> i32 {
        if self.overflow { ERR_RESP_TOO_SMALL } else { self.len as i32 }
    }
}

fn parse_cmd_from_json(bytes: &[u8]) -> Option<u32> {
    let needle = b"\"cmd\"";
    if bytes.len() < needle.len() + 3 || bytes[0] != b'{' {
        return None;
    }
    let mut i = 0usize;
    while i + needle.len() <= bytes.len() {
        if &bytes[i..i + needle.len()] == needle {
            let mut j = i + needle.len();
            while j < bytes.len() && (bytes[j] == b' ' || bytes[j] == b'\t' || bytes[j] == b'\r' || bytes[j] == b'\n') {
                j += 1;
            }
            if j >= bytes.len() || bytes[j] != b':' {
                return None;
            }
            j += 1;
            while j < bytes.len() && (bytes[j] == b' ' || bytes[j] == b'\t' || bytes[j] == b'\r' || bytes[j] == b'\n') {
                j += 1;
            }
            let mut val: u64 = 0;
            let mut digits = 0usize;
            while j < bytes.len() && bytes[j].is_ascii_digit() {
                val = val.checked_mul(10)?.checked_add((bytes[j] - b'0') as u64)?;
                digits += 1;
                j += 1;
            }
            if digits > 0 && val <= u32::MAX as u64 {
                return Some(val as u32);
            }
            return None;
        }
        i += 1;
    }
    None
}

const CAPS_JSON: &str = concat!(
    "{\"ui_version\":\"1.0\",\"app_id\":\"__PACKAGE_ID__\",\"app_name\":\"__NAME__\",",
    "\"viewport_tiles\":true,\"canvas_width\":512,\"canvas_height\":384,",
    "\"ui_ops\":{\"ui_manifest\":8,\"exec\":3,\"inspect\":17,\"doc_close\":5,\"thumbnail\":6,\"overlay\":7}}"
);

const UI_MANIFEST_JSON: &str = concat!(
    "{",
    "\"ui_version\":\"1.0\",",
    "\"app_id\":\"__PACKAGE_ID__\",",
    "\"app_name\":\"__NAME__\",",
    "\"menu_auto_split\":false,",
    "\"menus\":[",
      "{\"id\":\"menu_file\",\"label\":\"File\",\"menu_id\":129,\"items\":[",
        "{\"id\":\"file_reset\",\"label\":\"Reset\",\"kind\":\"item\",\"cmd\":101},",
        "{\"id\":\"file_sep\",\"label\":\"-\",\"kind\":\"separator\"},",
        "{\"id\":\"file_quit\",\"label\":\"Quit\",\"kind\":\"item\",\"shortcut\":\"Q\",\"cmd\":32767}",
      "]},",
      "{\"id\":\"menu_view\",\"label\":\"View\",\"menu_id\":130,\"items\":[",
        "{\"id\":\"view_grid\",\"label\":\"Toggle Grid\",\"kind\":\"item\",\"cmd\":201,\"check_bit\":0},",
        "{\"id\":\"view_accent\",\"label\":\"Cycle Accent\",\"kind\":\"item\",\"cmd\":202}",
      "]}",
    "],",
    "\"dock_panels\":[",
      "{\"id\":\"panel_main\",\"title\":\"Inspector\",\"tab_group\":\"main\",\"default_visible\":true,\"widgets\":[",
        "{\"id\":\"w_status\",\"type\":\"label\",\"text\":\"Ready\",\"bind\":\"status_text\"},",
        "{\"id\":\"w_grid\",\"type\":\"checkbox\",\"label\":\"Show Grid\",\"bind\":\"grid_enabled\",\"cmd\":201},",
        "{\"id\":\"w_cycle\",\"type\":\"button\",\"label\":\"Cycle Accent\",\"cmd\":202,\"variant\":\"primary\"}",
      "]}",
    "]",
    "}"
);

fn write_static(resp: &mut [u8], s: &str) -> i32 {
    let b = s.as_bytes();
    if b.len() > resp.len() {
        return ERR_RESP_TOO_SMALL;
    }
    resp[..b.len()].copy_from_slice(b);
    b.len() as i32
}

fn fill_pixel(st: &AppState, x: i32, y: i32) -> [u8; 4] {
    if st.grid_enabled && (x % 32 == 0 || y % 32 == 0) {
        return [42, 60, 82, 255];
    }
    match st.accent % 3 {
        0 => [24, 34, 48, 255],
        1 => [28, 44, 40, 255],
        _ => [42, 30, 48, 255],
    }
}

#[no_mangle]
pub extern "C" fn sh_abi_version() -> i32 {
    ABI_VERSION
}

#[no_mangle]
pub extern "C" fn sh_alloc(len: i32) -> i32 {
    let base = arena_base();
    unsafe { (*ALLOC.0.get()).alloc(len, base) }
}

#[no_mangle]
pub extern "C" fn sh_free(ptr: i32, len: i32) {
    let base = arena_base();
    unsafe { (*ALLOC.0.get()).free(ptr, len, base) }
}

#[no_mangle]
pub extern "C" fn sh_close(_handle: i32) -> i32 {
    unsafe {
        (*STATE.0.get()).reset();
        (*ALLOC.0.get()).reset();
    }
    0
}

#[no_mangle]
pub extern "C" fn sh_dispatch(
    _handle: i32,
    op: i32,
    req_ptr: i32,
    req_len: i32,
    resp_ptr: i32,
    resp_cap: i32,
) -> i32 {
    let (rp, rl) = match check_buf(req_ptr, req_len) {
        Some(v) => v,
        None => return ERR_BAD_ARGS,
    };
    let (op_ptr, oc) = match check_buf(resp_ptr, resp_cap) {
        Some(v) if v.1 > 0 && !v.0.is_null() => v,
        _ => return ERR_BAD_ARGS,
    };
    if rl > 0 && !rp.is_null() {
        let r_start = rp as usize;
        let o_start = op_ptr as usize;
        let r_end = match r_start.checked_add(rl) {
            Some(v) => v,
            None => return ERR_BAD_ARGS,
        };
        let o_end = match o_start.checked_add(oc) {
            Some(v) => v,
            None => return ERR_BAD_ARGS,
        };
        if !(r_end <= o_start || o_end <= r_start) {
            return ERR_BAD_ARGS;
        }
    }
    let req = if rl == 0 { &[] } else { unsafe { slice::from_raw_parts(rp as *const u8, rl) } };
    let resp = unsafe { slice::from_raw_parts_mut(op_ptr, oc) };
    let st = unsafe { &mut *STATE.0.get() };

    match op {
        OP_CAPS => write_static(resp, CAPS_JSON),
        OP_UI_MANIFEST => write_static(resp, UI_MANIFEST_JSON),
        OP_INSPECT => {
            let mut jb = JsonBuf::new(resp);
            jb.push_raw("{\"ui_version\":\"1.0\",\"doc_handle\":1,\"doc_rev\":");
            jb.push_u32(st.rev);
            jb.push_raw(",\"doc_title\":\"__NAME__\",\"doc_width\":512,\"doc_height\":384,\"doc_dirty\":");
            jb.push_bool(st.dirty);
            jb.push_raw(",\"enable_bits\":\"0x000000ff\",\"check_bits\":");
            jb.push_raw(if st.grid_enabled { "\"0x00000001\"" } else { "\"0x00000000\"" });
            jb.push_raw(",\"scalars\":{\"grid_enabled\":");
            jb.push_bool(st.grid_enabled);
            jb.push_raw(",\"accent\":");
            jb.push_u32(st.accent as u32);
            jb.push_raw("}}");
            jb.finish()
        }
        OP_OVERLAY => {
            let mut jb = JsonBuf::new(resp);
            jb.push_raw("{\"version\":\"1.0\",\"doc_handle\":1,\"doc_rev\":");
            jb.push_u32(st.rev);
            jb.push_raw(",\"grid\":{\"enabled\":");
            jb.push_bool(st.grid_enabled);
            jb.push_raw(",\"step_x\":32.0,\"step_y\":32.0,\"subdivisions\":2,\"color\":\"#2E4057\"}}");
            jb.finish()
        }
        OP_EXEC => {
            let cmd = match parse_cmd_from_json(req) {
                Some(c) => c,
                None => return write_static(resp, "{\"ok\":false,\"error\":\"BAD_JSON\"}"),
            };
            match cmd {
                101 => st.reset(),
                201 => {
                    st.grid_enabled = !st.grid_enabled;
                    st.rev = st.rev.saturating_add(1);
                    st.dirty = true;
                }
                202 => {
                    st.accent = st.accent.wrapping_add(1) % 3;
                    st.rev = st.rev.saturating_add(1);
                    st.dirty = true;
                }
                32767 => return write_static(resp, "{\"ok\":true,\"quit\":true}"),
                _ => return write_static(resp, "{\"ok\":false,\"error\":\"UNKNOWN_CMD\"}"),
            }
            let mut jb = JsonBuf::new(resp);
            jb.push_raw("{\"ok\":true,\"cmd\":");
            jb.push_u32(cmd);
            jb.push_raw(",\"doc_rev\":");
            jb.push_u32(st.rev);
            jb.push_raw("}");
            jb.finish()
        }
        OP_DOC_CLOSE => {
            st.reset();
            write_static(resp, "{\"ok\":true,\"closed\":true,\"doc_handle\":0}")
        }
        OP_THUMBNAIL => {
            if !req.is_empty() && req[0] != b'{' {
                return ERR_BAD_REQ;
            }
            let (tw, th) = (64usize, 48usize);
            let total = 8 + tw * th * 4;
            if total > resp.len() {
                return ERR_RESP_TOO_SMALL;
            }
            resp[0..2].copy_from_slice(&(tw as u16).to_le_bytes());
            resp[2..4].copy_from_slice(&(th as u16).to_le_bytes());
            resp[4..6].copy_from_slice(&0u16.to_le_bytes());
            resp[6..8].copy_from_slice(&0u16.to_le_bytes());
            for ty in 0..th {
                let sy = ((ty as i32) * CANVAS_H) / (th as i32);
                for tx in 0..tw {
                    let sx = ((tx as i32) * CANVAS_W) / (tw as i32);
                    let px = fill_pixel(st, sx, sy);
                    let dst = 8 + (ty * tw + tx) * 4;
                    resp[dst..dst + 4].copy_from_slice(&px);
                }
            }
            total as i32
        }
        _ => ERR_BAD_OP,
    }
}

#[no_mangle]
pub extern "C" fn sh_render_tile(
    _handle: i32,
    x: i32,
    y: i32,
    w: i32,
    h: i32,
    out_ptr: i32,
    out_cap: i32,
) -> i32 {
    if w <= 0 || h <= 0 || w > MAX_TILE_DIM || h > MAX_TILE_DIM || x < 0 || y < 0 {
        return ERR_BAD_TILE;
    }
    if x.checked_add(w).is_none() || y.checked_add(h).is_none() {
        return ERR_BAD_TILE;
    }
    let need = match (w as usize).checked_mul(h as usize).and_then(|p| p.checked_mul(4)) {
        Some(n) => n,
        None => return ERR_BAD_TILE,
    };
    if out_cap < 0 || (out_cap as usize) < need {
        return ERR_RESP_TOO_SMALL;
    }
    let (op_ptr, _) = match check_buf(out_ptr, need as i32) {
        Some(v) if !v.0.is_null() => v,
        _ => return ERR_BAD_ARGS,
    };
    let pixels = unsafe { slice::from_raw_parts_mut(op_ptr, need) };
    let st = unsafe { &*STATE.0.get() };
    for ly in 0..h {
        for lx in 0..w {
            let px = fill_pixel(st, x + lx, y + ly);
            let dst = ((ly as usize) * (w as usize) + (lx as usize)) * 4;
            pixels[dst..dst + 4].copy_from_slice(&px);
        }
    }
    need as i32
}
"""
    return template.replace("__NAME__", name).replace("__PACKAGE_ID__", package_id)


def _build_sh(crate_name: str) -> str:
    return f"""#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${{BASH_SOURCE[0]}}")" && pwd)"
OUT_DIR="${{SCRIPT_DIR}}/build"
TARGET_DIR="${{OUT_DIR}}/target"
OUT_WASM="${{OUT_DIR}}/{crate_name}.wasm"
RAW_WASM="${{TARGET_DIR}}/wasm32-unknown-unknown/release/{crate_name}.wasm"

mkdir -p "${{OUT_DIR}}"

export RUSTFLAGS="-C link-arg=-zstack-size=65536 -C link-arg=--initial-memory=1572864 -C link-arg=--max-memory=16777216"

cargo build \\
  --manifest-path "${{SCRIPT_DIR}}/Cargo.toml" \\
  --target-dir "${{TARGET_DIR}}" \\
  --release \\
  --target wasm32-unknown-unknown \\
  --offline

python3 -B - "${{RAW_WASM}}" "${{OUT_WASM}}" <<'PY'
import hashlib
from pathlib import Path
import sys

def read_uleb(buf: bytes, pos: int) -> tuple[int, int]:
    val = 0
    shift = 0
    while True:
        b = buf[pos]
        pos += 1
        val |= (b & 0x7F) << shift
        if (b & 0x80) == 0:
            return val, pos
        shift += 7

def enc_uleb(val: int) -> bytes:
    out = bytearray()
    while True:
        b = val & 0x7F
        val >>= 7
        if val:
            b |= 0x80
        out.append(b)
        if not val:
            return bytes(out)

def read_str(buf: bytes, pos: int) -> tuple[str, int]:
    n, pos = read_uleb(buf, pos)
    return buf[pos : pos + n].decode("utf-8"), pos + n

raw = Path(sys.argv[1]).read_bytes()
assert raw[:8] == b"\\x00asm\\x01\\x00\\x00\\x00"
out = bytearray(raw[:8])
pos = 8
imports = 0
has_start = False
exports = []
max_pages = None
while pos < len(raw):
    sid = raw[pos]
    pos += 1
    slen, pos = read_uleb(raw, pos)
    assert pos + slen <= len(raw), f"truncated wasm section {{sid}}"
    body = raw[pos : pos + slen]
    pos += slen
    if sid == 2:
        imports, _ = read_uleb(body, 0)
    elif sid == 8:
        has_start = True
    elif sid == 5:
        cnt, mp = read_uleb(body, 0)
        assert cnt == 1
        flags = body[mp]
        mp += 1
        _, mp = read_uleb(body, mp)
        if flags & 1:
            max_pages, mp = read_uleb(body, mp)
    if sid == 7:
        cnt, ep = read_uleb(body, 0)
        kept = []
        for _ in range(cnt):
            start = ep
            ename, ep = read_str(body, ep)
            ep += 1
            _, ep = read_uleb(body, ep)
            if ename not in ("__data_end", "__heap_base"):
                kept.append(body[start:ep])
                exports.append(ename)
        nb = enc_uleb(len(kept)) + b"".join(kept)
        out.append(sid)
        out.extend(enc_uleb(len(nb)))
        out.extend(nb)
    else:
        out.append(sid)
        out.extend(enc_uleb(slen))
        out.extend(body)

assert imports == 0, f"expected 0 imports, got {{imports}}"
assert not has_start, "start section forbidden"
assert max_pages is not None and 1 <= max_pages <= 256, f"bad max_pages: {{max_pages}}"
expected = sorted(["memory", "sh_abi_version", "sh_alloc", "sh_close", "sh_dispatch", "sh_free", "sh_render_tile"])
assert sorted(exports) == expected, f"bad exports: {{sorted(exports)}}"
Path(sys.argv[2]).write_bytes(out)
print(f"Built {{sys.argv[2]}}: bytes={{len(out)}} sha256={{hashlib.sha256(out).hexdigest()}} max_pages={{max_pages}}")
PY
"""


def _readme_md(name: str, crate_name: str, package_id: str, creator: str) -> str:
    return f"""# {name}

Zero-C Hybrid 1.0 application running over `SheepHybridUI 1.0` (`package_id`: `{package_id}`, creator: `{creator}`).

## Build the Wasm engine

```sh
bash build.sh
```

Output: `build/{crate_name}.wasm` (0 imports, no start section, explicit `max_pages <= 256`, exact 7 Hybrid ABI 1.0 exports).

## Package onto the generic `SheepHybridShell.bin`

Zero Classic Mac OS 9 C code is required. Reuse the prebuilt generic shell binary with `pack.py`:

```sh
python3 -B tools/hybrid/pack.py \\
  --input path/to/SheepHybridShell.bin \\
  --payload build/{crate_name}.wasm \\
  --output build/{name}-hybrid.bin \\
  --package-id {package_id} \\
  --app-version 1.0.0 \\
  --name {name} \\
  --optional-features 1 \\
  --requested-mem-mib 16
```

## Verify and sign

```sh
python3 -B tools/hybrid/verify.py build/{name}-hybrid.bin --json

python3 -B tools/hybrid/sign.py sign \\
  --input build/{name}-hybrid.bin \\
  --output build/{name}-signed.bin \\
  --key /path/to/publisher.pem \\
  --publisher-id com.example.publisher

python3 -B tools/hybrid/verify.py --require-signed build/{name}-signed.bin --json
```
"""


def scaffold_app(
    *,
    name: str,
    package_id: str,
    creator: str,
    out: str | Path,
    force: bool = False,
) -> Path:
    validate_name(name)
    validate_package_id(package_id)
    validate_creator(creator)
    out_dir = validate_output_dir(out, force=force)

    crate_name = name.lower()
    if out_dir.exists() and force:
        for entry in out_dir.iterdir():
            if entry.is_symlink() or not entry.is_dir():
                entry.unlink()
            else:
                shutil.rmtree(entry)
    out_dir.mkdir(parents=True, exist_ok=True)
    (out_dir / "src").mkdir(parents=True, exist_ok=True)

    (out_dir / "Cargo.toml").write_text(_cargo_toml(crate_name), encoding="utf-8")
    (out_dir / "app.json").write_text(_app_json(name, package_id, creator), encoding="utf-8")
    (out_dir / "src" / "lib.rs").write_text(_lib_rs(name, package_id), encoding="utf-8")
    build_sh = out_dir / "build.sh"
    build_sh.write_text(_build_sh(crate_name), encoding="utf-8")
    build_sh.chmod(0o755)
    (out_dir / "README.md").write_text(
        _readme_md(name, crate_name, package_id, creator), encoding="utf-8"
    )
    return out_dir


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--name", required=True, help="App name (^[A-Za-z][A-Za-z0-9_]{1,23}$)")
    parser.add_argument("--package-id", required=True, help="Lowercase package ID (^[a-z0-9][a-z0-9._-]{0,63}$)")
    parser.add_argument("--creator", required=True, help="Exact 4-character printable ASCII Mac creator code")
    parser.add_argument("--out", required=True, help="Destination directory for generated app")
    parser.add_argument("--force", action="store_true", help="Overwrite non-empty destination directory")
    args = parser.parse_args(argv)
    try:
        out_dir = scaffold_app(
            name=args.name,
            package_id=args.package_id,
            creator=args.creator,
            out=args.out,
            force=args.force,
        )
    except ValueError as exc:
        print(f"error: {exc}", file=sys.stderr)
        return 2
    print(f"Scaffolded zero-C Hybrid 1.0 app {args.name} at {out_dir}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
