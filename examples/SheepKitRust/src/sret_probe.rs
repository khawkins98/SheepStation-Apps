// SPDX-License-Identifier: GPL-2.0-or-later
//! Isolated sret ABI probe kept strictly outside public SheepKit bindings.
//! SheepKit itself requires explicit output pointers and scalars across extern "C".

#[repr(C)]
#[derive(Clone, Copy, PartialEq, Eq)]
pub struct SheepIsolatedS16 {
    pub a: u32,
    pub b: u32,
    pub c: u32,
    pub d: u32,
}

const _: () = assert!(
    core::mem::size_of::<SheepIsolatedS16>() == 16
        && core::mem::align_of::<SheepIsolatedS16>() == 4
);

#[no_mangle]
pub extern "C" fn sheep_isolated_sret16(seed: u32) -> SheepIsolatedS16 {
    let a = seed ^ 0xA5A5_5A5A;
    let b = a.rotate_left(7).wrapping_add(0x1357_9BDF);
    let c = b.rotate_right(5) ^ 0x2468_ACE0;
    let d = a.wrapping_add(b).wrapping_add(c);
    SheepIsolatedS16 { a, b, c, d }
}

#[no_mangle]
pub unsafe extern "C" fn sheep_isolated_out16(seed: u32, out: *mut SheepIsolatedS16) {
    if out.is_null() {
        return;
    }
    *out = sheep_isolated_sret16(seed);
}
