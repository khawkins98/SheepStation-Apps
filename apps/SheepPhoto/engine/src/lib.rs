//! Generic WebAssembly Module ABI `1.1` exports for SheepPhoto's headless PhotoCraft engine.
//!
//! Exact 10 exports (`optional_features = 0x0007`):
//!   memory, sh_abi_version, sh_alloc, sh_free, sh_dispatch, sh_close,
//!   sh_render_tile, sh_stream_commit, sh_stream_export, sh_render_surface

pub mod adjust;
pub mod engine;
pub mod filters;
pub mod m6;
pub mod schema;
pub mod ui_manifest;

use std::alloc::{Layout, alloc, dealloc};
use std::cell::RefCell;
use std::collections::BTreeMap;

use engine::{ABI_VERSION, ERR_BAD_ARG, ERR_LIMIT, ERR_TOO_SMALL, Engine, MAX_ALLOC_BYTES};

thread_local! {
    static ENGINE: RefCell<Engine> = RefCell::new(Engine::new());
    static ALLOCS: RefCell<BTreeMap<usize, usize>> = const { RefCell::new(BTreeMap::new()) };
    /// Zero-copy exported buffers from `sh_stream_export`, kept as `Vec<u8>` so
    /// `sh_free(ptr, len)` drops them with their exact original allocation layout.
    static EXPORT_BUFS: RefCell<BTreeMap<usize, Vec<u8>>> = const { RefCell::new(BTreeMap::new()) };
}

const ALLOC_ALIGN: usize = 8;
const MAX_ACTIVE_ALLOCS: usize = 64;

#[cfg(target_arch = "wasm32")]
fn linear_memory_bytes() -> usize {
    core::arch::wasm32::memory_size::<0>().saturating_mul(65536)
}

fn ranges_overlap(a: (usize, usize), b: (usize, usize)) -> bool {
    if a.1 == 0 || b.1 == 0 {
        return false;
    }
    let a_end = a.0.saturating_add(a.1);
    let b_end = b.0.saturating_add(b.1);
    a.0 < b_end && b.0 < a_end
}

fn check_range(ptr: i32, len: i32) -> Option<(usize, usize)> {
    if ptr <= 0 || len < 0 {
        return None;
    }
    let addr = ptr as usize;
    let size = len as usize;
    let end = addr.checked_add(size)?;
    #[cfg(target_arch = "wasm32")]
    {
        if end > i32::MAX as usize || end > linear_memory_bytes() {
            return None;
        }
    }
    #[cfg(not(target_arch = "wasm32"))]
    {
        let _ = end;
    }
    Some((addr, size))
}

/// Allocate a tracked buffer aligned to `ALLOC_ALIGN` so `sh_free(ptr, len)` can always release it.
fn alloc_tracked(size: usize) -> Option<usize> {
    if size == 0 || size > MAX_ALLOC_BYTES || size > i32::MAX as usize {
        return None;
    }
    let too_many = ALLOCS.with(|m| m.borrow().len()) + EXPORT_BUFS.with(|m| m.borrow().len()) >= MAX_ACTIVE_ALLOCS;
    if too_many {
        return None;
    }
    let layout = Layout::from_size_align(size, ALLOC_ALIGN).ok()?;
    let ptr = unsafe { alloc(layout) };
    if ptr.is_null() {
        return None;
    }
    let addr = ptr as usize;
    #[cfg(target_arch = "wasm32")]
    {
        if addr == 0 || addr.checked_add(size).is_none_or(|end| end > i32::MAX as usize) {
            unsafe { dealloc(ptr, layout) };
            return None;
        }
    }
    ALLOCS.with(|m| {
        m.borrow_mut().insert(addr, size);
    });
    Some(addr)
}

#[unsafe(no_mangle)]
pub extern "C" fn sh_abi_version() -> i32 {
    ABI_VERSION
}

#[unsafe(no_mangle)]
pub extern "C" fn sh_alloc(len: i32) -> i32 {
    if len <= 0 {
        return 0;
    }
    match alloc_tracked(len as usize) {
        Some(addr) => addr as i32,
        None => 0,
    }
}

#[unsafe(no_mangle)]
pub extern "C" fn sh_free(ptr: i32, len: i32) {
    if ptr <= 0 || len <= 0 {
        return;
    }
    let addr = ptr as usize;
    let size = len as usize;
    let dropped_export = EXPORT_BUFS.with(|m| {
        let mut map = m.borrow_mut();
        if map.get(&addr).is_some_and(|v| v.len() == size) {
            map.remove(&addr)
        } else {
            None
        }
    });
    if dropped_export.is_some() {
        return;
    }
    let matched = ALLOCS.with(|m| {
        let mut map = m.borrow_mut();
        if map.get(&addr).copied() == Some(size) {
            map.remove(&addr);
            true
        } else {
            false
        }
    });
    if !matched {
        return;
    }
    if let Ok(layout) = Layout::from_size_align(size, ALLOC_ALIGN) {
        unsafe { dealloc(addr as *mut u8, layout) };
    }
}

#[unsafe(no_mangle)]
pub extern "C" fn sh_close(handle: i32) -> i32 {
    ENGINE.with(|e| e.borrow_mut().close(handle))
}

#[unsafe(no_mangle)]
pub extern "C" fn sh_dispatch(
    handle: i32,
    op: i32,
    req_ptr: i32,
    req_len: i32,
    resp_ptr: i32,
    resp_cap: i32,
) -> i32 {
    if req_len < 0 || resp_cap <= 0 {
        return ERR_BAD_ARG;
    }
    let Some((resp_addr, resp_len)) = check_range(resp_ptr, resp_cap) else {
        return ERR_BAD_ARG;
    };
    let (req_range, result) = if req_len == 0 {
        ((0, 0), ENGINE.with(|e| e.borrow_mut().dispatch(handle, op, &[], resp_len)))
    } else {
        let Some((req_addr, req_size)) = check_range(req_ptr, req_len) else {
            return ERR_BAD_ARG;
        };
        if ranges_overlap((req_addr, req_size), (resp_addr, resp_len)) {
            return ERR_BAD_ARG;
        }
        let r = {
            let req = unsafe { std::slice::from_raw_parts(req_addr as *const u8, req_size) };
            ENGINE.with(|e| e.borrow_mut().dispatch(handle, op, req, resp_len))
        };
        ((req_addr, req_size), r)
    };
    let _ = req_range;
    let bytes = match result {
        Ok(b) => b,
        Err(code) => return code,
    };
    if bytes.len() > resp_len {
        return ERR_TOO_SMALL;
    }
    if !bytes.is_empty() {
        let out = unsafe { std::slice::from_raw_parts_mut(resp_addr as *mut u8, bytes.len()) };
        out.copy_from_slice(&bytes);
    }
    bytes.len() as i32
}

#[unsafe(no_mangle)]
pub extern "C" fn sh_render_tile(
    handle: i32,
    x: i32,
    y: i32,
    w: i32,
    h: i32,
    out_ptr: i32,
    out_cap: i32,
) -> i32 {
    if out_cap <= 0 {
        return ERR_BAD_ARG;
    }
    let Some((out_addr, out_len)) = check_range(out_ptr, out_cap) else {
        return ERR_BAD_ARG;
    };
    let out = unsafe { std::slice::from_raw_parts_mut(out_addr as *mut u8, out_len) };
    match ENGINE.with(|e| e.borrow().render_tile(handle, x, y, w, h, out)) {
        Ok(n) => n as i32,
        Err(code) => code,
    }
}

/// Render a full viewport surface in opaque straight-alpha RGBA8 (`alpha = 255`).
///
/// Signature matches Hybrid 1.1 `sh_render_surface(doc, w, h, arg0, arg1, ts_ms) -> ptr`,
/// with `arg0 = scroll_x`, `arg1 = scroll_y`, and `ts_ms = zoom_pct` (`<= 0` => `100`).
/// Returns a pointer into `Engine::surface_buf` valid until the next `sh_render_surface`
/// or `sh_close` call, or `0` on error.
#[unsafe(no_mangle)]
pub extern "C" fn sh_render_surface(
    doc_handle: i32,
    width: i32,
    height: i32,
    arg0: i32,
    arg1: i32,
    ts_ms: i32,
) -> i32 {
    let (ptr, len) = match ENGINE.with(|e| {
        e.borrow_mut()
            .render_surface(doc_handle, width, height, arg0, arg1, ts_ms)
    }) {
        Ok(pair) => pair,
        Err(_) => return 0,
    };
    let addr = ptr as usize;
    if addr == 0 || len == 0 {
        return 0;
    }
    let Some(end) = addr.checked_add(len) else {
        return 0;
    };
    if end > i32::MAX as usize {
        return 0;
    }
    #[cfg(target_arch = "wasm32")]
    {
        if end > linear_memory_bytes() {
            return 0;
        }
    }
    addr as i32
}

/// Commit a streamed input buffer (`STREAM_KIND_OPEN_PCRAFT = 1`).
///
/// The input slice borrow ends immediately after `stream_commit` returns so callers
/// can immediately reclaim `data_ptr` with `sh_free(data_ptr, data_len)`.
#[unsafe(no_mangle)]
pub extern "C" fn sh_stream_commit(
    handle: i32,
    kind: i32,
    meta_ptr: i32,
    meta_len: i32,
    data_ptr: i32,
    data_len: i32,
    resp_ptr: i32,
    resp_cap: i32,
) -> i32 {
    if meta_len < 0 || data_len <= 0 || resp_cap <= 0 {
        return ERR_BAD_ARG;
    }
    let Some((resp_addr, resp_len)) = check_range(resp_ptr, resp_cap) else {
        return ERR_BAD_ARG;
    };
    let Some((data_addr, data_size)) = check_range(data_ptr, data_len) else {
        return ERR_BAD_ARG;
    };
    if ranges_overlap((data_addr, data_size), (resp_addr, resp_len)) {
        return ERR_BAD_ARG;
    }
    let meta_range = if meta_len == 0 {
        (0, 0)
    } else {
        let Some((meta_addr, meta_size)) = check_range(meta_ptr, meta_len) else {
            return ERR_BAD_ARG;
        };
        if ranges_overlap((meta_addr, meta_size), (resp_addr, resp_len)) {
            return ERR_BAD_ARG;
        }
        (meta_addr, meta_size)
    };

    // Keep immutable borrows strictly scoped before creating the mutable output slice.
    let result = {
        let meta = if meta_range.1 == 0 {
            &[][..]
        } else {
            unsafe { std::slice::from_raw_parts(meta_range.0 as *const u8, meta_range.1) }
        };
        let data = unsafe { std::slice::from_raw_parts(data_addr as *const u8, data_size) };
        ENGINE.with(|e| e.borrow_mut().stream_commit(handle, kind, meta, data, resp_len))
    };
    let bytes = match result {
        Ok(b) => b,
        Err(code) => return code,
    };
    if bytes.len() > resp_len {
        return ERR_TOO_SMALL;
    }
    if !bytes.is_empty() {
        let out = unsafe { std::slice::from_raw_parts_mut(resp_addr as *mut u8, bytes.len()) };
        out.copy_from_slice(&bytes);
    }
    bytes.len() as i32
}

/// Export a streamed payload (`STREAM_KIND_SAVE_PCRAFT = 2`).
///
/// Allocates the returned buffer with the same tracked allocator as `sh_alloc`,
/// writes the byte length as little-endian `u32` to `*out_len_ptr`, and returns
/// `data_ptr > 0` (to be released via `sh_free(data_ptr, out_len)`), or a negative
/// error code on failure.
#[unsafe(no_mangle)]
pub extern "C" fn sh_stream_export(
    handle: i32,
    kind: i32,
    meta_ptr: i32,
    meta_len: i32,
    out_len_ptr: i32,
) -> i32 {
    if meta_len < 0 {
        return ERR_BAD_ARG;
    }
    let Some((len_addr, _)) = check_range(out_len_ptr, 4) else {
        return ERR_BAD_ARG;
    };
    unsafe {
        std::slice::from_raw_parts_mut(len_addr as *mut u8, 4).copy_from_slice(&0u32.to_le_bytes());
    }
    let meta = if meta_len == 0 {
        &[][..]
    } else {
        let Some((meta_addr, meta_size)) = check_range(meta_ptr, meta_len) else {
            return ERR_BAD_ARG;
        };
        unsafe { std::slice::from_raw_parts(meta_addr as *const u8, meta_size) }
    };

    let mut bytes = match ENGINE.with(|e| e.borrow_mut().stream_export(handle, kind, meta)) {
        Ok(b) => b,
        Err(code) => return code,
    };
    let len = bytes.len();
    if len == 0 || len > MAX_ALLOC_BYTES || len > i32::MAX as usize {
        return ERR_LIMIT;
    }
    let too_many = ALLOCS.with(|m| m.borrow().len()) + EXPORT_BUFS.with(|m| m.borrow().len()) >= MAX_ACTIVE_ALLOCS;
    if too_many {
        return ERR_LIMIT;
    }
    let dst_addr = bytes.as_mut_ptr() as usize;
    if dst_addr == 0 || dst_addr.checked_add(len).is_none_or(|end| end > i32::MAX as usize) {
        return ERR_LIMIT;
    }
    #[cfg(target_arch = "wasm32")]
    {
        let mem_bytes = linear_memory_bytes();
        if dst_addr.checked_add(len).is_none_or(|end| end > mem_bytes) {
            return ERR_LIMIT;
        }
    }
    let Some((final_len_addr, _)) = check_range(out_len_ptr, 4) else {
        return ERR_BAD_ARG;
    };
    // Hand ownership to `EXPORT_BUFS` without copying so peak save memory stays bounded.
    EXPORT_BUFS.with(|m| {
        m.borrow_mut().insert(dst_addr, bytes);
    });
    let len_le = (len as u32).to_le_bytes();
    unsafe {
        std::slice::from_raw_parts_mut(final_len_addr as *mut u8, 4).copy_from_slice(&len_le);
    }
    dst_addr as i32
}
