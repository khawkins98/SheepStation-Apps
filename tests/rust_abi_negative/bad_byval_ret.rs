// SPDX-License-Identifier: GPL-2.0-or-later
// Negative ABI fixture 2: returning a Classic Toolbox aggregate by value across extern "C".
#![no_std]

#[repr(C, packed(2))]
pub struct Rect {
    pub top: i16,
    pub left: i16,
    pub bottom: i16,
    pub right: i16,
}

#[no_mangle]
pub extern "C" fn bad_byval_rect_ret(w: i16, h: i16) -> Rect {
    Rect {
        top: 0,
        left: 0,
        bottom: h,
        right: w,
    }
}
