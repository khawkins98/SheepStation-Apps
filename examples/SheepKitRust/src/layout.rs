// SPDX-License-Identifier: GPL-2.0-or-later
//! Compile-time and boundary-runtime Classic Mac OS mac68k ABI layout mirrors.

use core::mem::{align_of, offset_of, size_of};

pub const SHEEP_ABI_OK: i32 = 0;
pub const SHEEP_ABI_ERR_ARG: i32 = -1;
pub const SHEEP_ABI_ERR_OOM: i32 = -2;
pub const SHEEP_ABI_ERR_LAYOUT_MISMATCH: i32 = -3;
pub const SHEEP_ABI_ERR_VERIFY: i32 = -4;

pub const SHEEP_LAYOUT_MAGIC: u32 = 0x534C_4159; // 'SLAY'
pub const SHEEP_BUNDLE_MAGIC: u32 = 0x5342_4E44; // 'SBND'

pub const KIND_POINT: u32 = 1;
pub const KIND_RECT: u32 = 2;
pub const KIND_RGB_COLOR: u32 = 3;
pub const KIND_EVENT_RECORD: u32 = 4;
pub const KIND_FS_SPEC: u32 = 5;
pub const KIND_CINFO_PB_REC: u32 = 6;
pub const KIND_HPARAM_BLOCK_REC: u32 = 7;

#[repr(C, packed(2))]
#[derive(Clone, Copy, Default)]
pub struct Point {
    pub v: i16,
    pub h: i16,
}

#[repr(C, packed(2))]
#[derive(Clone, Copy, Default)]
pub struct Rect {
    pub top: i16,
    pub left: i16,
    pub bottom: i16,
    pub right: i16,
}

#[repr(C, packed(2))]
#[derive(Clone, Copy, Default)]
pub struct RGBColor {
    pub red: u16,
    pub green: u16,
    pub blue: u16,
}

#[repr(C, packed(2))]
#[derive(Clone, Copy, Default)]
pub struct EventRecord {
    pub what: u16,
    pub message: u32,
    pub when: u32,
    pub where_: Point,
    pub modifiers: u16,
}

#[repr(C, packed(2))]
#[derive(Clone, Copy)]
pub struct FSSpec {
    pub v_ref_num: i16,
    pub par_id: i32,
    pub name: [u8; 64],
}

impl Default for FSSpec {
    fn default() -> Self {
        Self {
            v_ref_num: 0,
            par_id: 0,
            name: [0u8; 64],
        }
    }
}

#[repr(C, packed(2))]
#[derive(Clone, Copy)]
pub struct CInfoPBRec {
    pub raw_words: [u16; 54],
}

#[repr(C, packed(2))]
#[derive(Clone, Copy)]
pub struct HParamBlockRec {
    pub raw_words: [u16; 61],
}

#[repr(C)]
#[derive(Clone, Copy, Default)]
pub struct SheepLayoutDesc {
    pub magic: u32,
    pub kind: u32,
    pub size: u32,
    pub align: u32,
    pub field_count: u32,
    pub offsets: [u32; 8],
}

#[repr(C)]
#[derive(Clone, Copy, Default)]
pub struct SheepAbiBundle {
    pub magic: u32,
    pub seq: u32,
    pub checksum: u32,
    pub flags: u32,
    pub x: i32,
    pub y: i32,
    pub stamp_hi: u32,
    pub stamp_lo: u32,
    pub label: [u8; 16],
}

// Compile-time mac68k ABI assertions matching Multiverse.h in kit/SheepKit/RustAbi.h.
const _: () = {
    assert!(size_of::<Point>() == 4 && align_of::<Point>() == 2);
    assert!(offset_of!(Point, v) == 0 && offset_of!(Point, h) == 2);

    assert!(size_of::<Rect>() == 8 && align_of::<Rect>() == 2);
    assert!(offset_of!(Rect, top) == 0);
    assert!(offset_of!(Rect, left) == 2);
    assert!(offset_of!(Rect, bottom) == 4);
    assert!(offset_of!(Rect, right) == 6);

    assert!(size_of::<RGBColor>() == 6 && align_of::<RGBColor>() == 2);
    assert!(offset_of!(RGBColor, red) == 0);
    assert!(offset_of!(RGBColor, green) == 2);
    assert!(offset_of!(RGBColor, blue) == 4);

    assert!(size_of::<EventRecord>() == 16 && align_of::<EventRecord>() == 2);
    assert!(offset_of!(EventRecord, what) == 0);
    assert!(offset_of!(EventRecord, message) == 2);
    assert!(offset_of!(EventRecord, when) == 6);
    assert!(offset_of!(EventRecord, where_) == 10);
    assert!(offset_of!(EventRecord, modifiers) == 14);

    assert!(size_of::<FSSpec>() == 70 && align_of::<FSSpec>() == 2);
    assert!(offset_of!(FSSpec, v_ref_num) == 0);
    assert!(offset_of!(FSSpec, par_id) == 2);
    assert!(offset_of!(FSSpec, name) == 6);

    assert!(size_of::<CInfoPBRec>() == 108 && align_of::<CInfoPBRec>() == 2);
    assert!(size_of::<HParamBlockRec>() == 122 && align_of::<HParamBlockRec>() == 2);

    assert!(size_of::<SheepLayoutDesc>() == 52 && align_of::<SheepLayoutDesc>() == 4);
    assert!(size_of::<SheepAbiBundle>() == 48 && align_of::<SheepAbiBundle>() == 4);
    assert!(offset_of!(SheepAbiBundle, stamp_hi) == 24);
    assert!(offset_of!(SheepAbiBundle, stamp_lo) == 28);
    assert!(offset_of!(SheepAbiBundle, label) == 32);
};

pub fn check_layout_desc(desc: &SheepLayoutDesc) -> bool {
    if desc.magic != SHEEP_LAYOUT_MAGIC {
        return false;
    }
    match desc.kind {
        KIND_POINT => {
            desc.size == size_of::<Point>() as u32
                && desc.align == align_of::<Point>() as u32
                && desc.field_count == 2
                && desc.offsets[0] == offset_of!(Point, v) as u32
                && desc.offsets[1] == offset_of!(Point, h) as u32
        }
        KIND_RECT => {
            desc.size == size_of::<Rect>() as u32
                && desc.align == align_of::<Rect>() as u32
                && desc.field_count == 4
                && desc.offsets[0] == offset_of!(Rect, top) as u32
                && desc.offsets[1] == offset_of!(Rect, left) as u32
                && desc.offsets[2] == offset_of!(Rect, bottom) as u32
                && desc.offsets[3] == offset_of!(Rect, right) as u32
        }
        KIND_RGB_COLOR => {
            desc.size == size_of::<RGBColor>() as u32
                && desc.align == align_of::<RGBColor>() as u32
                && desc.field_count == 3
                && desc.offsets[0] == offset_of!(RGBColor, red) as u32
                && desc.offsets[1] == offset_of!(RGBColor, green) as u32
                && desc.offsets[2] == offset_of!(RGBColor, blue) as u32
        }
        KIND_EVENT_RECORD => {
            desc.size == size_of::<EventRecord>() as u32
                && desc.align == align_of::<EventRecord>() as u32
                && desc.field_count == 5
                && desc.offsets[0] == offset_of!(EventRecord, what) as u32
                && desc.offsets[1] == offset_of!(EventRecord, message) as u32
                && desc.offsets[2] == offset_of!(EventRecord, when) as u32
                && desc.offsets[3] == offset_of!(EventRecord, where_) as u32
                && desc.offsets[4] == offset_of!(EventRecord, modifiers) as u32
        }
        KIND_FS_SPEC => {
            desc.size == size_of::<FSSpec>() as u32
                && desc.align == align_of::<FSSpec>() as u32
                && desc.field_count == 3
                && desc.offsets[0] == offset_of!(FSSpec, v_ref_num) as u32
                && desc.offsets[1] == offset_of!(FSSpec, par_id) as u32
                && desc.offsets[2] == offset_of!(FSSpec, name) as u32
        }
        KIND_CINFO_PB_REC => {
            desc.size == size_of::<CInfoPBRec>() as u32
                && desc.align == align_of::<CInfoPBRec>() as u32
                && desc.field_count == 3
                && desc.offsets[0] == 18
                && desc.offsets[1] == 28
                && desc.offsets[2] == 48
        }
        KIND_HPARAM_BLOCK_REC => {
            desc.size == size_of::<HParamBlockRec>() as u32
                && desc.align == align_of::<HParamBlockRec>() as u32
                && desc.field_count == 3
                && desc.offsets[0] == 18
                && desc.offsets[1] == 22
                && desc.offsets[2] == 28
        }
        _ => false,
    }
}
