// SPDX-License-Identifier: GPL-2.0-or-later
// Negative ABI fixture 4: FSSpec with natural C alignment instead of mac68k packed(2).
#![no_std]

use core::mem::{align_of, offset_of, size_of};

#[repr(C)]
pub struct BadFSSpec {
    pub v_ref_num: i16,
    pub par_id: i32,
    pub name: [u8; 64],
}

// Must fail compile-time layout verification against Multiverse.h (70 bytes, align 2, par_id @ 2).
const _: () = {
    assert!(size_of::<BadFSSpec>() == 70);
    assert!(align_of::<BadFSSpec>() == 2);
    assert!(offset_of!(BadFSSpec, par_id) == 2);
    assert!(offset_of!(BadFSSpec, name) == 6);
};
