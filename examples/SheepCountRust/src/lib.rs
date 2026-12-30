#![no_std]

extern crate alloc;

use alloc::string::String;
use alloc::vec::Vec;

#[cfg(not(test))]
use core::alloc::{GlobalAlloc, Layout};
#[cfg(not(test))]
use core::panic::PanicInfo;

pub const SHEEP_RUST_OK: i32 = 0;
pub const SHEEP_RUST_ERR_ARG: i32 = -1;
pub const SHEEP_RUST_ERR_OOM: i32 = -2;

#[cfg(not(test))]
extern "C" {
    fn sheep_rt_alloc(size: usize, align: usize) -> *mut u8;
    fn sheep_rt_free(ptr: *mut u8);
    fn sheep_rt_abort() -> !;
}

#[cfg(not(test))]
struct MacPtrAlloc;

#[cfg(not(test))]
unsafe impl GlobalAlloc for MacPtrAlloc {
    unsafe fn alloc(&self, layout: Layout) -> *mut u8 {
        if layout.size() == 0 {
            return layout.align() as *mut u8;
        }
        sheep_rt_alloc(layout.size(), layout.align())
    }

    unsafe fn dealloc(&self, ptr: *mut u8, layout: Layout) {
        if layout.size() != 0 && !ptr.is_null() {
            sheep_rt_free(ptr);
        }
    }
}

#[cfg(not(test))]
#[global_allocator]
static ALLOCATOR: MacPtrAlloc = MacPtrAlloc;

#[cfg(not(test))]
#[panic_handler]
fn panic(_info: &PanicInfo) -> ! {
    // Classic Mac OS 9 cannot unwind across C or Toolbox frames; terminate cleanly.
    unsafe { sheep_rt_abort() }
}

/// Pure `core` scalar calculation with no heap allocation or global state.
#[no_mangle]
pub extern "C" fn sheep_rust_core_tally(count: u32, salt: u32) -> u32 {
    let mut acc: u32 = 0x811c_9dc5 ^ salt;
    let steps = if count > 4096 { 4096 } else { count };
    let mut i: u32 = 0;
    while i <= steps {
        acc ^= i.wrapping_mul(0x9e37_79b1).wrapping_add(count);
        acc = acc.rotate_left(5).wrapping_mul(0x0100_0193);
        i += 1;
    }
    acc ^ (count.wrapping_shl(16))
}

/// Separate `alloc` demonstration: must run on the application thread only.
#[no_mangle]
pub extern "C" fn sheep_rust_alloc_tally(
    count: u32,
    out_sum: *mut u32,
    out_bytes: *mut u32,
) -> i32 {
    if out_sum.is_null() || out_bytes.is_null() {
        return SHEEP_RUST_ERR_ARG;
    }

    let len = ((count as usize) % 32) + 4;
    let mut items = Vec::<u32>::new();
    if items.try_reserve_exact(len).is_err() {
        return SHEEP_RUST_ERR_OOM;
    }

    let mut i: usize = 0;
    while i < len {
        let v = ((i as u32).wrapping_add(1)).wrapping_mul(count.wrapping_add(3));
        items.push(v);
        i += 1;
    }

    let mut sum: u32 = 0;
    for &item in items.iter() {
        sum = sum.wrapping_add(item);
    }

    let mut text = String::new();
    if text.try_reserve_exact(32).is_err() {
        return SHEEP_RUST_ERR_OOM;
    }
    if core::fmt::write(&mut text, format_args!("n={} sum={:08x}", len, sum)).is_err() {
        return SHEEP_RUST_ERR_ARG;
    }
    let vec_bytes = len.saturating_mul(core::mem::size_of::<u32>());
    let total_bytes = vec_bytes.saturating_add(text.len());

    unsafe {
        *out_sum = sum ^ (text.len() as u32);
        *out_bytes = total_bytes as u32;
    }
    SHEEP_RUST_OK
}

/// Explicit out-of-memory path: requests `request_bytes` using fallible `try_reserve_exact`.
#[no_mangle]
pub extern "C" fn sheep_rust_alloc_oom_check(request_bytes: u32) -> i32 {
    if request_bytes == 0 {
        return SHEEP_RUST_ERR_ARG;
    }
    let mut buf = Vec::<u8>::new();
    if buf.try_reserve_exact(request_bytes as usize).is_err() {
        return SHEEP_RUST_ERR_OOM;
    }
    // Touch the first byte so an unexpected success cannot be elided.
    buf.push(0x5a);
    SHEEP_RUST_OK
}

#[cfg(test)]
mod tests {
    use super::*;
    use core::ptr::null_mut;

    #[test]
    fn core_tally_changes_with_input() {
        let a = sheep_rust_core_tally(0, 0x1357_2468);
        let b = sheep_rust_core_tally(1, 0x1357_2468);
        let c = sheep_rust_core_tally(2, 0x1357_2468);
        assert_ne!(a, b);
        assert_ne!(b, c);
        assert_ne!(a, sheep_rust_core_tally(0, 0x1357_2469));
    }

    #[test]
    fn alloc_tally_handles_null_and_computes() {
        let mut sum = 0u32;
        let mut bytes = 0u32;
        assert_eq!(
            sheep_rust_alloc_tally(0, null_mut(), &mut bytes),
            SHEEP_RUST_ERR_ARG
        );
        assert_eq!(
            sheep_rust_alloc_tally(0, &mut sum, null_mut()),
            SHEEP_RUST_ERR_ARG
        );
        assert_eq!(sheep_rust_alloc_tally(3, &mut sum, &mut bytes), SHEEP_RUST_OK);
        assert!(bytes > 0);
        assert_ne!(sum, 0);
    }
}
