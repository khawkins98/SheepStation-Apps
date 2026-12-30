// SPDX-License-Identifier: GPL-2.0-or-later
#![no_std]

extern crate alloc;

pub mod layout;
pub mod sret_probe;

use alloc::vec::Vec;
use core::ffi::c_void;
use core::ptr::{addr_of, addr_of_mut};

#[cfg(not(test))]
use core::alloc::{GlobalAlloc, Layout};
#[cfg(not(test))]
use core::panic::PanicInfo;

use layout::{
    check_layout_desc, EventRecord, FSSpec, Point, RGBColor, Rect, SheepAbiBundle,
    SheepLayoutDesc, SHEEP_ABI_ERR_ARG, SHEEP_ABI_ERR_LAYOUT_MISMATCH, SHEEP_ABI_ERR_OOM,
    SHEEP_ABI_OK, SHEEP_BUNDLE_MAGIC,
};

pub type SheepRustTransformFn =
    Option<unsafe extern "C" fn(idx: u32, pt: *const Point, out_color: *mut RGBColor) -> u32>;

pub type SheepCAccumCb = Option<
    unsafe extern "C" fn(
        step: u32,
        bundle: *const SheepAbiBundle,
        io_rect: *mut Rect,
        ctx: *mut c_void,
    ) -> i32,
>;

extern "C" {
    fn sheep_tb_pt_in_rect(pt: *const Point, r: *const Rect) -> u8;
}

#[cfg(not(test))]
extern "C" {
    fn sheep_rt_alloc(size: usize, align: usize) -> *mut u8;
    fn sheep_rt_free(ptr: *mut u8);
    fn sheep_rt_abort() -> !;
    fn sheep_rt_live_allocs() -> usize;
    fn sheep_c_interleaved_fp_sink(
        i0: u32, f0: f64, i1: u32, f1: f64,
        i2: u32, f2: f64, i3: u32, f3: f64,
        i4: u32, f4: f64, i5: u32, f5: f64,
        i6: u32, f6: f64, i7: u32, f7: f64,
        i8: u32, f8: f64, i9: u32, f9: f64,
        i10: u32, f10: f64, i11: u32, f11: f64,
        i12: u32, f12: f64, i13: u32, f13: f64,
        i14: u32, f14: f64, i15: u32, f15: f64,
        out_fp_sum: *mut f64,
        out_tag: *mut u64,
    ) -> u32;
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
fn on_panic(_info: &PanicInfo) -> ! {
    unsafe { sheep_rt_abort() }
}

fn fnv_step(mut h: u32, v: u32) -> u32 {
    h ^= v;
    h = h.wrapping_mul(0x0100_0193);
    h.rotate_left(5)
}

fn bundle_checksum(b: &SheepAbiBundle) -> u32 {
    let mut h = 0x811C_9DC5u32;
    h = fnv_step(h, b.magic);
    h = fnv_step(h, b.seq);
    h = fnv_step(h, b.flags);
    h = fnv_step(h, b.x as u32);
    h = fnv_step(h, b.y as u32);
    h = fnv_step(h, b.stamp_hi);
    h = fnv_step(h, b.stamp_lo);
    for &byte in &b.label {
        h = fnv_step(h, byte as u32);
    }
    h
}

#[no_mangle]
pub unsafe extern "C" fn sheep_abi_scalar_fold(
    a: u32,
    b: i32,
    c: u64,
    d: i64,
    out_u64: *mut u64,
    out_i64: *mut i64,
) -> u32 {
    if out_u64.is_null() || out_i64.is_null() {
        return 0;
    }
    let u = c
        .wrapping_add((a as u64).wrapping_mul(0x0001_0001_0001_0001u64))
        ^ ((b as u32 as u64) << 17);
    let s = d
        .wrapping_sub((b as i64).wrapping_mul(1009))
        .wrapping_add((a as i64) * 37);
    *out_u64 = u;
    *out_i64 = s;
    let hi = (u >> 32) as u32;
    let lo = u as u32;
    let shi = ((s as u64) >> 32) as u32;
    let slo = s as u32;
    hi ^ lo.rotate_left(7) ^ shi.rotate_left(13) ^ slo
}

#[no_mangle]
pub unsafe extern "C" fn sheep_abi_interleaved_fp(
    i0: u32, f0: f64,
    i1: u32, f1: f64,
    i2: u32, f2: f64,
    i3: u32, f3: f64,
    i4: u32, f4: f64,
    i5: u32, f5: f64,
    i6: u32, f64_6: f64,
    i7: u32, f7: f64,
    i8: u32, f8: f64,
    i9: u32, f9: f64,
    i10: u32, f10: f64,
    i11: u32, f11: f64,
    i12: u32, f12: f64,
    i13: u32, f13: f64,
    i14: u32, f14: f64,
    i15: u32, f15: f64,
    out_fp_sum: *mut f64,
    out_tag: *mut u64,
) -> u32 {
    if out_fp_sum.is_null() || out_tag.is_null() {
        return 0;
    }
    let ints = [
        i0, i1, i2, i3, i4, i5, i6, i7, i8, i9, i10, i11, i12, i13, i14, i15,
    ];
    let floats = [
        f0, f1, f2, f3, f4, f5, f64_6, f7, f8, f9, f10, f11, f12, f13, f14, f15,
    ];
    let mut sum = 0.0f64;
    let mut tag: u64 = 0x1234_5678_9ABC_DEF0u64;
    let mut idx = 0usize;
    while idx < 16 {
        let weight = (idx as f64) + 1.0f64;
        sum += floats[idx] * weight;
        let q = (floats[idx] * 4.0f64) as i64;
        tag = tag.rotate_left(5) ^ ((ints[idx] as u64).wrapping_mul(0x9E37_79B9u64)) ^ (q as u64);
        idx += 1;
    }
    *out_fp_sum = sum;
    *out_tag = tag;
    ((tag >> 32) as u32) ^ (tag as u32)
}

#[no_mangle]
pub unsafe extern "C" fn sheep_abi_interleaved_fp_rust_to_c(
    cycle: u32,
    out_fp_sum: *mut f64,
    out_tag: *mut u64,
) -> u32 {
    if out_fp_sum.is_null() || out_tag.is_null() {
        return 0;
    }
    let mut ints = [0u32; 16];
    let mut fps = [0.0f64; 16];
    let mut idx = 0usize;
    while idx < 16 {
        let mag = 1.25f64 + 0.5f64 * (idx as f64) + 0.25f64 * ((cycle & 3) as f64);
        ints[idx] = (0x100u32 + (idx as u32) * 17u32) ^ (cycle.wrapping_mul(13u32));
        fps[idx] = if (idx & 1) != 0 { -mag } else { mag };
        idx += 1;
    }

    #[cfg(not(test))]
    let dig = sheep_c_interleaved_fp_sink(
        ints[0], fps[0], ints[1], fps[1], ints[2], fps[2], ints[3], fps[3],
        ints[4], fps[4], ints[5], fps[5], ints[6], fps[6], ints[7], fps[7],
        ints[8], fps[8], ints[9], fps[9], ints[10], fps[10], ints[11], fps[11],
        ints[12], fps[12], ints[13], fps[13], ints[14], fps[14], ints[15], fps[15],
        out_fp_sum, out_tag,
    );
    #[cfg(test)]
    let dig = sheep_abi_interleaved_fp(
        ints[0], fps[0], ints[1], fps[1], ints[2], fps[2], ints[3], fps[3],
        ints[4], fps[4], ints[5], fps[5], ints[6], fps[6], ints[7], fps[7],
        ints[8], fps[8], ints[9], fps[9], ints[10], fps[10], ints[11], fps[11],
        ints[12], fps[12], ints[13], fps[13], ints[14], fps[14], ints[15], fps[15],
        out_fp_sum, out_tag,
    );
    dig
}

#[no_mangle]
pub unsafe extern "C" fn sheep_abi_point_shim_probe(
    r: *const Rect,
    hit_pt: *const Point,
    miss_pt: *const Point,
    out_hit: *mut u8,
    out_miss: *mut u8,
) -> i32 {
    if r.is_null() || hit_pt.is_null() || miss_pt.is_null() || out_hit.is_null() || out_miss.is_null() {
        return SHEEP_ABI_ERR_ARG;
    }
    let hit = sheep_tb_pt_in_rect(hit_pt, r);
    let miss = sheep_tb_pt_in_rect(miss_pt, r);
    *out_hit = hit;
    *out_miss = miss;
    SHEEP_ABI_OK
}

#[no_mangle]
pub unsafe extern "C" fn sheep_abi_fill_bundle(
    seq: u32,
    x: i32,
    y: i32,
    stamp: u64,
    label: *const u8,
    label_len: u32,
    out_bundle: *mut SheepAbiBundle,
) -> i32 {
    if out_bundle.is_null() || (label_len > 0 && label.is_null()) {
        return SHEEP_ABI_ERR_ARG;
    }
    let mut b = SheepAbiBundle {
        magic: SHEEP_BUNDLE_MAGIC,
        seq,
        checksum: 0,
        flags: 0x0001_0000 | (seq & 0xFFFF),
        x,
        y,
        stamp_hi: (stamp >> 32) as u32,
        stamp_lo: stamp as u32,
        label: [0u8; 16],
    };
    let copy_n = if (label_len as usize) > 15 {
        15
    } else {
        label_len as usize
    };
    let mut i = 0usize;
    while i < copy_n {
        b.label[i] = *label.add(i);
        i += 1;
    }
    b.checksum = bundle_checksum(&b);
    *out_bundle = b;
    SHEEP_ABI_OK
}

#[no_mangle]
pub unsafe extern "C" fn sheep_abi_roundtrip_event_fsspec(
    ev_desc: *const SheepLayoutDesc,
    ev: *mut EventRecord,
    fs_desc: *const SheepLayoutDesc,
    fs: *mut FSSpec,
    out_digest: *mut u32,
) -> i32 {
    if ev_desc.is_null() || ev.is_null() || fs_desc.is_null() || fs.is_null() || out_digest.is_null() {
        return SHEEP_ABI_ERR_ARG;
    }
    if !check_layout_desc(&*ev_desc) || (*ev_desc).kind != layout::KIND_EVENT_RECORD {
        return SHEEP_ABI_ERR_LAYOUT_MISMATCH;
    }
    if !check_layout_desc(&*fs_desc) || (*fs_desc).kind != layout::KIND_FS_SPEC {
        return SHEEP_ABI_ERR_LAYOUT_MISMATCH;
    }

    // Access mac68k packed(2) fields via unaligned reads/writes.
    let what = addr_of!((*ev).what).read_unaligned();
    let msg = addr_of!((*ev).message).read_unaligned();
    let when = addr_of!((*ev).when).read_unaligned();
    let where_pt = addr_of!((*ev).where_).read_unaligned();
    let mods = addr_of!((*ev).modifiers).read_unaligned();

    addr_of_mut!((*ev).message).write_unaligned(msg ^ 0x00FF_00FF);
    addr_of_mut!((*ev).when).write_unaligned(when.wrapping_add(17));
    addr_of_mut!((*ev).where_).write_unaligned(Point {
        v: where_pt.v.wrapping_add(3),
        h: where_pt.h.wrapping_add(5),
    });
    addr_of_mut!((*ev).modifiers).write_unaligned(mods ^ 0x0100);

    let vref = addr_of!((*fs).v_ref_num).read_unaligned();
    let par_id = addr_of!((*fs).par_id).read_unaligned();
    let name_len = (*fs).name[0];
    addr_of_mut!((*fs).par_id).write_unaligned(par_id.wrapping_add(42));
    if (name_len as usize) < 63 {
        let idx = (name_len as usize) + 1;
        (*fs).name[idx] = b'!';
        (*fs).name[0] = name_len + 1;
    }

    let mut d = 0x55AA_1234u32;
    d = fnv_step(d, what as u32);
    d = fnv_step(d, msg);
    d = fnv_step(d, when);
    d = fnv_step(d, ((where_pt.v as u16 as u32) << 16) | (where_pt.h as u16 as u32));
    d = fnv_step(d, mods as u32);
    d = fnv_step(d, vref as u16 as u32);
    d = fnv_step(d, par_id as u32);
    d = fnv_step(d, name_len as u32);
    *out_digest = d;
    SHEEP_ABI_OK
}

unsafe extern "C" fn rust_transform_cb(
    idx: u32,
    pt: *const Point,
    out_color: *mut RGBColor,
) -> u32 {
    if pt.is_null() || out_color.is_null() {
        return 0;
    }
    let p = addr_of!(*pt).read_unaligned();
    let r = (((p.h as i32 * 257) + (idx as i32 * 13)) & 0xFFFF) as u16;
    let g = (((p.v as i32 * 257) + (idx as i32 * 29)) & 0xFFFF) as u16;
    let b = ((r ^ g) ^ 0x5A5A) as u16;
    addr_of_mut!((*out_color).red).write_unaligned(r);
    addr_of_mut!((*out_color).green).write_unaligned(g);
    addr_of_mut!((*out_color).blue).write_unaligned(b);
    ((r as u32) << 16) | (g as u32) ^ (b as u32)
}

#[no_mangle]
pub extern "C" fn sheep_abi_get_rust_callback() -> SheepRustTransformFn {
    Some(rust_transform_cb)
}

#[no_mangle]
pub unsafe extern "C" fn sheep_abi_invoke_c_callback(
    cb: SheepCAccumCb,
    ctx: *mut c_void,
    steps: u32,
    io_rect: *mut Rect,
    out_digest: *mut u32,
) -> i32 {
    let cb_fn = match cb {
        Some(f) => f,
        None => return SHEEP_ABI_ERR_ARG,
    };
    if io_rect.is_null() || out_digest.is_null() || steps == 0 || steps > 64 {
        return SHEEP_ABI_ERR_ARG;
    }
    let mut acc = 0x3141_5926u32;
    let mut step = 0u32;
    while step < steps {
        let mut bundle = SheepAbiBundle::default();
        let rc = sheep_abi_fill_bundle(
            step + 1,
            (step as i32) * 10 - 5,
            (step as i32) * 20 + 3,
            0x0102_0304_0506_0700u64 + step as u64,
            b"cb-step".as_ptr(),
            7,
            &mut bundle,
        );
        if rc != SHEEP_ABI_OK {
            return rc;
        }
        let cb_rc = cb_fn(step, &bundle, io_rect, ctx);
        if cb_rc < 0 {
            return cb_rc;
        }
        let rect_now = addr_of!(*io_rect).read_unaligned();
        acc = fnv_step(acc, cb_rc as u32);
        acc = fnv_step(acc, bundle.checksum);
        acc = fnv_step(acc, ((rect_now.left as u16 as u32) << 16) | (rect_now.top as u16 as u32));
        acc = fnv_step(acc, ((rect_now.right as u16 as u32) << 16) | (rect_now.bottom as u16 as u32));
        step += 1;
    }
    *out_digest = acc;
    SHEEP_ABI_OK
}

#[no_mangle]
pub unsafe extern "C" fn sheep_abi_verify_layout(desc: *const SheepLayoutDesc) -> i32 {
    if desc.is_null() {
        return SHEEP_ABI_ERR_ARG;
    }
    if check_layout_desc(&*desc) {
        SHEEP_ABI_OK
    } else {
        SHEEP_ABI_ERR_LAYOUT_MISMATCH
    }
}

#[no_mangle]
pub unsafe extern "C" fn sheep_abi_guard_fsspec_update(
    desc: *const SheepLayoutDesc,
    spec: *mut FSSpec,
    delta_vref: i16,
    new_par_id: i32,
) -> i32 {
    if desc.is_null() || spec.is_null() {
        return SHEEP_ABI_ERR_ARG;
    }
    // Reject mismatched layouts before any dereference of `spec`.
    if !check_layout_desc(&*desc) || (*desc).kind != layout::KIND_FS_SPEC {
        return SHEEP_ABI_ERR_LAYOUT_MISMATCH;
    }
    let old_vref = addr_of!((*spec).v_ref_num).read_unaligned();
    addr_of_mut!((*spec).v_ref_num).write_unaligned(old_vref.wrapping_add(delta_vref));
    addr_of_mut!((*spec).par_id).write_unaligned(new_par_id);
    SHEEP_ABI_OK
}

fn live_allocs_now() -> u32 {
    #[cfg(not(test))]
    unsafe {
        sheep_rt_live_allocs() as u32
    }
    #[cfg(test)]
    {
        1u32
    }
}

#[no_mangle]
pub unsafe extern "C" fn sheep_abi_oom_live_buffer_probe(
    live_len: u32,
    oom_bytes: u32,
    out_live_allocs_during: *mut u32,
    out_live_allocs_after: *mut u32,
    out_live_crc: *mut u32,
) -> i32 {
    if live_len == 0
        || live_len > 65536
        || oom_bytes == 0
        || out_live_allocs_during.is_null()
        || out_live_allocs_after.is_null()
        || out_live_crc.is_null()
    {
        return SHEEP_ABI_ERR_ARG;
    }

    let mut live: Vec<u8> = Vec::new();
    if live.try_reserve_exact(live_len as usize).is_err() {
        return SHEEP_ABI_ERR_OOM;
    }
    let mut i = 0u32;
    while i < live_len {
        live.push(((i.wrapping_mul(37) ^ 0xA5) & 0xFF) as u8);
        i += 1;
    }

    let allocs_before_oom = live_allocs_now();

    let mut doom: Vec<u8> = Vec::new();
    let oom_rejected = doom.try_reserve_exact(oom_bytes as usize).is_err();
    let allocs_during = live_allocs_now();
    *out_live_allocs_during = allocs_during;

    if !oom_rejected || allocs_during != allocs_before_oom {
        return SHEEP_ABI_ERR_ARG;
    }

    // Verify all bytes of the retained live buffer stayed untouched across OOM failure.
    let mut crc = 0x811C_9DC5u32;
    let mut idx = 0u32;
    for &b in &live {
        let expected = ((idx.wrapping_mul(37) ^ 0xA5) & 0xFF) as u8;
        if b != expected {
            return SHEEP_ABI_ERR_ARG;
        }
        crc = fnv_step(crc, b as u32);
        idx += 1;
    }
    *out_live_crc = crc;

    drop(live);
    *out_live_allocs_after = live_allocs_now();
    SHEEP_ABI_OK
}

#[cfg(test)]
mod tests {
    use super::*;

    #[no_mangle]
    extern "C" fn sheep_tb_pt_in_rect(pt: *const Point, r: *const Rect) -> u8 {
        unsafe {
            let p = addr_of!(*pt).read_unaligned();
            let rect = addr_of!(*r).read_unaligned();
            if p.h >= rect.left && p.h < rect.right && p.v >= rect.top && p.v < rect.bottom {
                1
            } else {
                0
            }
        }
    }

    #[test]
    fn scalar_and_layout_match() {
        unsafe {
            let mut u = 0u64;
            let mut s = 0i64;
            let digest = sheep_abi_scalar_fold(0x1122_3344, -77, 0x0102_0304_0506_0708, -900, &mut u, &mut s);
            assert_ne!(digest, 0);
            assert_ne!(u, 0);

            let mut desc = SheepLayoutDesc {
                magic: layout::SHEEP_LAYOUT_MAGIC,
                kind: layout::KIND_FS_SPEC,
                size: 70,
                align: 2,
                field_count: 3,
                offsets: [0, 2, 6, 0, 0, 0, 0, 0],
            };
            assert_eq!(sheep_abi_verify_layout(&desc), SHEEP_ABI_OK);
            desc.size = 72; // natural padding mismatch
            desc.offsets[1] = 4;
            assert_eq!(sheep_abi_verify_layout(&desc), SHEEP_ABI_ERR_LAYOUT_MISMATCH);
        }
    }

    #[test]
    fn oom_keeps_live_buffer_intact() {
        let mut live: Vec<u8> = Vec::new();
        assert!(live.try_reserve_exact(256).is_ok());
        for i in 0..256u32 {
            live.push(((i.wrapping_mul(37) ^ 0xA5) & 0xFF) as u8);
        }
        let mut doom: Vec<u8> = Vec::new();
        assert!(doom.try_reserve_exact(isize::MAX as usize).is_err());
        for (i, &b) in live.iter().enumerate() {
            assert_eq!(b, (((i as u32).wrapping_mul(37) ^ 0xA5) & 0xFF) as u8);
        }
    }
}
