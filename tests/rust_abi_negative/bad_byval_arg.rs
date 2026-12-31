// SPDX-License-Identifier: GPL-2.0-or-later
// Negative ABI fixture 1: passing a Classic Toolbox aggregate by value across extern "C".
#![no_std]

#[repr(C, packed(2))]
pub struct Point {
    pub v: i16,
    pub h: i16,
}

#[no_mangle]
pub extern "C" fn bad_byval_point_arg(pt: Point) -> i32 {
    (pt.v as i32) + (pt.h as i32)
}
