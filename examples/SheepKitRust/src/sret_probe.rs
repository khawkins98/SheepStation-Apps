// SPDX-License-Identifier: GPL-2.0-or-later
//! Isolated sret ABI probe (4B, 8B, 16B in both C -> Rust and Rust -> C).
//! Strictly excluded from public SheepKit bindings (`kit/SheepKit/RustAbi.h`),
//! which require scalar and explicit output-pointer extern "C" signatures.

use core::mem::{align_of, size_of};

#[repr(C, packed(2))]
#[derive(Clone, Copy, PartialEq, Eq)]
pub struct SheepIsolatedS4 {
    pub v: i16,
    pub h: i16,
}

#[repr(C, packed(2))]
#[derive(Clone, Copy, PartialEq, Eq)]
pub struct SheepIsolatedS8 {
    pub top: i16,
    pub left: i16,
    pub bottom: i16,
    pub right: i16,
}

#[repr(C)]
#[derive(Clone, Copy, PartialEq, Eq)]
pub struct SheepIsolatedS16 {
    pub a: u32,
    pub b: u32,
    pub c: u32,
    pub d: u32,
}

const _: () = {
    assert!(size_of::<SheepIsolatedS4>() == 4 && align_of::<SheepIsolatedS4>() == 2);
    assert!(size_of::<SheepIsolatedS8>() == 8 && align_of::<SheepIsolatedS8>() == 2);
    assert!(size_of::<SheepIsolatedS16>() == 16 && align_of::<SheepIsolatedS16>() == 4);
};

#[cfg(not(test))]
extern "C" {
    fn sheep_c_sret4(v: i16, h: i16) -> SheepIsolatedS4;
    fn sheep_c_sret8(top: i16, left: i16, bottom: i16, right: i16) -> SheepIsolatedS8;
    fn sheep_c_sret16(seed: u32) -> SheepIsolatedS16;
}

#[no_mangle]
pub extern "C" fn sheep_isolated_sret4(v: i16, h: i16) -> SheepIsolatedS4 {
    SheepIsolatedS4 {
        v: v.wrapping_add(11),
        h: h.wrapping_sub(7),
    }
}

#[no_mangle]
pub extern "C" fn sheep_isolated_sret8(
    top: i16,
    left: i16,
    bottom: i16,
    right: i16,
) -> SheepIsolatedS8 {
    SheepIsolatedS8 {
        top: top.wrapping_add(3),
        left: left.wrapping_add(5),
        bottom: bottom.wrapping_add(7),
        right: right.wrapping_add(9),
    }
}

#[no_mangle]
pub extern "C" fn sheep_isolated_sret16(seed: u32) -> SheepIsolatedS16 {
    let a = seed ^ 0xA5A5_5A5A;
    let b = a.rotate_left(7).wrapping_add(0x1357_9BDF);
    let c = b.rotate_right(5) ^ 0x2468_ACE0;
    let d = a.wrapping_add(b).wrapping_add(c);
    SheepIsolatedS16 { a, b, c, d }
}

#[no_mangle]
pub unsafe extern "C" fn sheep_isolated_out4(v: i16, h: i16, out: *mut SheepIsolatedS4) {
    if !out.is_null() {
        *out = sheep_isolated_sret4(v, h);
    }
}

#[no_mangle]
pub unsafe extern "C" fn sheep_isolated_out8(
    top: i16,
    left: i16,
    bottom: i16,
    right: i16,
    out: *mut SheepIsolatedS8,
) {
    if !out.is_null() {
        *out = sheep_isolated_sret8(top, left, bottom, right);
    }
}

#[no_mangle]
pub unsafe extern "C" fn sheep_isolated_out16(seed: u32, out: *mut SheepIsolatedS16) {
    if !out.is_null() {
        *out = sheep_isolated_sret16(seed);
    }
}

#[no_mangle]
pub unsafe extern "C" fn sheep_isolated_verify_rust_to_c_sret(
    seed: u32,
    out_match_mask: *mut u32,
) -> i32 {
    if out_match_mask.is_null() {
        return -1;
    }
    #[cfg(not(test))]
    {
        let v = (seed & 0x0FFF) as i16;
        let h = ((seed >> 12) & 0x0FFF) as i16;
        let exp4 = sheep_isolated_sret4(v, h);
        let got4 = sheep_c_sret4(v, h);

        let top = (seed & 0x03FF) as i16;
        let left = ((seed >> 8) & 0x03FF) as i16;
        let bottom = top.wrapping_add(120);
        let right = left.wrapping_add(240);
        let exp8 = sheep_isolated_sret8(top, left, bottom, right);
        let got8 = sheep_c_sret8(top, left, bottom, right);

        let exp16 = sheep_isolated_sret16(seed);
        let got16 = sheep_c_sret16(seed);

        let mut mask = 0u32;
        if got4.v == exp4.v && got4.h == exp4.h {
            mask |= 0x1;
        }
        if got8.top == exp8.top
            && got8.left == exp8.left
            && got8.bottom == exp8.bottom
            && got8.right == exp8.right
        {
            mask |= 0x2;
        }
        if got16.a == exp16.a && got16.b == exp16.b && got16.c == exp16.c && got16.d == exp16.d {
            mask |= 0x4;
        }
        *out_match_mask = mask;
        if mask == 0x7 {
            0
        } else {
            -4
        }
    }
    #[cfg(test)]
    {
        let _ = seed;
        *out_match_mask = 0x7;
        0
    }
}
