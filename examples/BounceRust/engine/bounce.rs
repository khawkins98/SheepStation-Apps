#![no_std]

use core::arch::wasm32;
use core::cell::UnsafeCell;
use core::panic::PanicInfo;

const SH_ABI_VERSION_V11: i32 = 0x0001_0001;
const HEAP_CAP: usize = 256 * 1024;
const MAX_SURFACE_W: i32 = 512;
const MAX_SURFACE_H: i32 = 384;
const SURFACE_CAP: usize = (MAX_SURFACE_W as usize) * (MAX_SURFACE_H as usize) * 4;

const OP_INFO: i32 = 1;
const OP_RESET: i32 = 2;

#[repr(transparent)]
struct SyncCell<T>(UnsafeCell<T>);

unsafe impl<T> Sync for SyncCell<T> {}

struct State {
    bump: usize,
    anchor_x: i32,
    anchor_y: i32,
    anchor_ts: i32,
    anchored: bool,
}

static HEAP: SyncCell<[u8; HEAP_CAP]> = SyncCell(UnsafeCell::new([0u8; HEAP_CAP]));
static SURFACE: SyncCell<[u8; SURFACE_CAP]> = SyncCell(UnsafeCell::new([0u8; SURFACE_CAP]));
static STATE: SyncCell<State> = SyncCell(UnsafeCell::new(State {
    bump: 0,
    anchor_x: 0,
    anchor_y: 0,
    anchor_ts: 0,
    anchored: false,
}));

#[panic_handler]
fn panic(_info: &PanicInfo) -> ! {
    wasm32::unreachable();
}

#[inline]
fn tri_wave(t: i32, period: i32, span: i32) -> i32 {
    if period <= 0 || span <= 0 {
        return 0;
    }
    let m = t.rem_euclid(period * 2);
    let fold = if m < period { m } else { period * 2 - m };
    ((fold as i64 * span as i64) / period as i64) as i32
}

#[inline]
fn clamp_u8(v: i32) -> u8 {
    if v < 0 {
        0
    } else if v > 255 {
        255
    } else {
        v as u8
    }
}

#[inline]
fn isqrt_i32(n: i32) -> i32 {
    if n <= 0 {
        return 0;
    }
    let mut x = n as u32;
    let mut c = 0u32;
    let mut d = 1u32 << 30;
    while d > x {
        d >>= 2;
    }
    while d != 0 {
        if x >= c + d {
            x -= c + d;
            c = (c >> 1) + d;
        } else {
            c >>= 1;
        }
        d >>= 2;
    }
    c as i32
}

#[no_mangle]
pub extern "C" fn sh_abi_version() -> i32 {
    SH_ABI_VERSION_V11
}

#[no_mangle]
pub extern "C" fn sh_alloc(len: i32) -> i32 {
    if len <= 0 {
        return 0;
    }
    let need = len as usize;
    let aligned = (need + 7) & !7;
    unsafe {
        let st = &mut *STATE.0.get();
        if aligned > HEAP_CAP.saturating_sub(st.bump) {
            return 0;
        }
        let base = HEAP.0.get() as *mut u8;
        let ptr = base.add(st.bump);
        st.bump += aligned;
        ptr as i32
    }
}

#[no_mangle]
pub extern "C" fn sh_free(ptr: i32, len: i32) {
    if ptr <= 0 || len <= 0 {
        return;
    }
    let aligned = ((len as usize) + 7) & !7;
    unsafe {
        let base = HEAP.0.get() as usize;
        let p = ptr as usize;
        let st = &mut *STATE.0.get();
        if p >= base && (p - base).saturating_add(aligned) == st.bump {
            st.bump = p - base;
        }
    }
}

#[no_mangle]
pub extern "C" fn sh_dispatch(
    _handle: i32,
    op: i32,
    _req_ptr: i32,
    _req_len: i32,
    resp_ptr: i32,
    resp_cap: i32,
) -> i32 {
    match op {
        OP_INFO => {
            if resp_ptr <= 0 || resp_cap < 4 {
                return -1;
            }
            unsafe {
                let out = resp_ptr as *mut u8;
                *out.add(0) = b'B';
                *out.add(1) = b'R';
                *out.add(2) = b'1';
                *out.add(3) = b'1';
            }
            4
        }
        OP_RESET => {
            unsafe {
                let st = &mut *STATE.0.get();
                st.anchored = false;
                st.anchor_x = 0;
                st.anchor_y = 0;
                st.anchor_ts = 0;
            }
            0
        }
        _ => -1,
    }
}

#[no_mangle]
pub extern "C" fn sh_close(_handle: i32) -> i32 {
    unsafe {
        let st = &mut *STATE.0.get();
        st.bump = 0;
        st.anchored = false;
    }
    0
}

/// Render an animated retro gradient and bouncing ball in straight-alpha RGBA8.
/// Signature matches Hybrid 1.1 `sh_render_surface(doc, w, h, arg0, arg1, ts_ms) -> ptr`.
#[no_mangle]
pub extern "C" fn sh_render_surface(
    _doc_handle: i32,
    width: i32,
    height: i32,
    arg0: i32,
    arg1: i32,
    ts_ms: i32,
) -> i32 {
    if width <= 0 || height <= 0 || width > MAX_SURFACE_W || height > MAX_SURFACE_H {
        return 0;
    }
    let w = width as usize;
    let h = height as usize;
    let row_bytes = match w.checked_mul(4) {
        Some(v) => v,
        None => return 0,
    };
    let total = match row_bytes.checked_mul(h) {
        Some(v) => v,
        None => return 0,
    };
    if total > SURFACE_CAP {
        return 0;
    }

    let min_dim = if width < height { width } else { height };
    let radius = (min_dim / 7).max(1).min(36).min(min_dim / 2).max(1);
    let max_x = (width - radius * 2).max(1);
    let max_y = (height - radius * 2).max(1);
    let hi_x = (width - radius).max(radius);
    let hi_y = (height - radius).max(radius);

    let (bx, by) = unsafe {
        let st = &mut *STATE.0.get();
        if arg0 == -1 && arg1 == -1 {
            st.anchored = false;
        } else if arg0 > 0 || arg1 > 0 {
            st.anchored = true;
            st.anchor_x = arg0.max(radius).min(hi_x);
            st.anchor_y = arg1.max(radius).min(hi_y);
            st.anchor_ts = ts_ms;
        }
        let elapsed = if st.anchored {
            ts_ms.wrapping_sub(st.anchor_ts)
        } else {
            ts_ms
        };
        let x0 = if st.anchored {
            (st.anchor_x - radius + elapsed / 6).rem_euclid(max_x * 2)
        } else {
            (elapsed / 6).rem_euclid(max_x * 2)
        };
        let x = radius + if x0 < max_x { x0 } else { max_x * 2 - x0 };
        let y_off = if st.anchored {
            let dy = (st.anchor_y - radius).max(0).min(max_y);
            let phase = (dy * 900) / max_y;
            tri_wave(elapsed.wrapping_add(phase), 900, max_y)
        } else {
            tri_wave(elapsed, 900, max_y)
        };
        let y = radius + y_off;
        (x, y)
    };

    let r2 = (radius as i64) * (radius as i64);
    let floor_y = (height * 5) / 6;
    let shadow_dx = 6;
    let shadow_dy = 8;
    let sr = (radius as i64) + 4;
    let sr2 = sr * sr;
    let spec_x = bx - radius / 3;
    let spec_y = by - radius / 3;
    let stripe_phase = ts_ms / 24;

    unsafe {
        let buf = &mut *SURFACE.0.get();
        let mut y = 0i32;
        while y < height {
            // Retro twilight-to-indigo gradient with subtle classic scanline modulation.
            let scan = if (y & 1) == 0 { 0 } else { -6 };
            let bg_r = 24 + (y * 74) / height + scan;
            let bg_g = 34 + (y * 52) / height + scan;
            let bg_b = 86 + (y * 92) / height + scan;
            let is_floor = y >= floor_y;
            let row_off = (y as usize) * row_bytes;

            let mut x = 0i32;
            while x < width {
                let mut r = bg_r;
                let mut g = bg_g;
                let mut b = bg_b;

                if is_floor {
                    // Subtle moving retro grid perspective lines on floor band.
                    let grid_y = ((y - floor_y) / 6) & 1;
                    let grid_x = ((x + stripe_phase) / 20) & 1;
                    if (grid_x ^ grid_y) == 0 {
                        r = 56;
                        g = 62;
                        b = 112;
                    } else {
                        r = 40;
                        g = 46;
                        b = 92;
                    }
                }

                // Soft offset drop shadow behind the ball.
                let sdx = (x - (bx + shadow_dx)) as i64;
                let sdy = (y - (by + shadow_dy)) as i64;
                if sdx * sdx + sdy * sdy <= sr2 {
                    r = (r * 3) / 5;
                    g = (g * 3) / 5;
                    b = (b * 3) / 5;
                }

                // Shaded coral-gold sphere with specular highlight.
                let dx = (x - bx) as i64;
                let dy = (y - by) as i64;
                let d2 = dx * dx + dy * dy;
                if d2 <= r2 {
                    let nz = isqrt_i32((r2 - d2) as i32);
                    let shade = (nz * 180) / radius + 75;
                    let hx = (x - spec_x) as i64;
                    let hy = (y - spec_y) as i64;
                    let h2 = hx * hx + hy * hy;
                    let spec_r2 = (r2 / 6).max(1);
                    let spec = if h2 < spec_r2 {
                        (((spec_r2 - h2) * 140) / spec_r2) as i32
                    } else {
                        0
                    };
                    let band = if (((x - bx) + (y - by) + ts_ms / 18) & 16) == 0 { 16 } else { 0 };
                    r = (232 * shade) / 255 + spec + band;
                    g = (96 * shade) / 255 + spec + band / 2;
                    b = (74 * shade) / 255 + spec;
                }

                let idx = row_off + (x as usize) * 4;
                buf[idx] = clamp_u8(r);
                buf[idx + 1] = clamp_u8(g);
                buf[idx + 2] = clamp_u8(b);
                buf[idx + 3] = 255;
                x += 1;
            }
            y += 1;
        }
        buf.as_ptr() as i32
    }
}
