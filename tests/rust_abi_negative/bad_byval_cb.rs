// SPDX-License-Identifier: GPL-2.0-or-later
// Negative ABI fixture 3: callback function pointer taking a by-value aggregate.
#![no_std]

#[repr(C, packed(2))]
pub struct EventRecord {
    pub what: u16,
    pub message: u32,
    pub when: u32,
    pub v: i16,
    pub h: i16,
    pub modifiers: u16,
}

pub type BadEventCallback = Option<unsafe extern "C" fn(ev: EventRecord) -> i32>;

#[no_mangle]
pub extern "C" fn bad_register_cb(_cb: BadEventCallback) -> i32 {
    0
}
