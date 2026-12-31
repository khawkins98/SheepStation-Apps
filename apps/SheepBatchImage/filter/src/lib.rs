// SPDX-License-Identifier: GPL-2.0-or-later
//! Pure `#![no_std]` (`core`-only) 24-bit BGR BMP tile filter for Mac OS 9.
//!
//! Zero `alloc`, zero `std`, zero Toolbox calls, zero floating-point / `libm`,
//! and zero mutable static state. Operates exclusively on caller-owned slices
//! with overflow-checked stride/offset arithmetic and explicit zeroing of
//! padded row-tail bytes.

#![no_std]

#[cfg(not(test))]
use core::panic::PanicInfo;

pub const BATCH_OK: i32 = 0;
pub const BATCH_ERR_DIMS: i32 = -1;
pub const BATCH_ERR_STRIDE: i32 = -2;
pub const BATCH_ERR_TILE: i32 = -3;
pub const BATCH_ERR_BUF: i32 = -4;
pub const BATCH_ERR_BMP: i32 = -5;

pub const BATCH_MAX_DIM: u32 = 2048;
pub const BATCH_BMP_HEADER_SIZE: u32 = 54;
pub const BATCH_MAX_IMAGE_BYTES: u32 = 16 * 1024 * 1024;

#[cfg(not(test))]
extern "C" {
    fn sheep_batch_abort() -> !;
}

#[cfg(not(test))]
#[panic_handler]
fn on_panic(_info: &PanicInfo) -> ! {
    // A worker task may be running this, so the application decides how to stop.
    // The usual sheep_rt_abort is only for the application thread.
    unsafe { sheep_batch_abort() }
}

/// Test build only: a real panic, so a guest run can check how one ends.
#[cfg(all(feature = "faults", not(test)))]
#[no_mangle]
pub extern "C" fn sheep_batch_fault_panic() {
    panic!();
}

#[inline]
fn checked_min_stride(width: u32) -> Option<u32> {
    if width == 0 || width > BATCH_MAX_DIM {
        return None;
    }
    let raw = width.checked_mul(3)?;
    let padded = raw.checked_add(3)? & !3u32;
    Some(padded)
}

#[inline]
fn read_le_u16(buf: &[u8], off: usize) -> u16 {
    u16::from_le_bytes([buf[off], buf[off + 1]])
}

#[inline]
fn read_le_u32(buf: &[u8], off: usize) -> u32 {
    u32::from_le_bytes([buf[off], buf[off + 1], buf[off + 2], buf[off + 3]])
}

#[inline]
fn read_le_i32(buf: &[u8], off: usize) -> i32 {
    i32::from_le_bytes([buf[off], buf[off + 1], buf[off + 2], buf[off + 3]])
}

#[inline]
fn write_le_u16(buf: &mut [u8], off: usize, v: u16) {
    let b = v.to_le_bytes();
    buf[off] = b[0];
    buf[off + 1] = b[1];
}

#[inline]
fn write_le_u32(buf: &mut [u8], off: usize, v: u32) {
    let b = v.to_le_bytes();
    buf[off] = b[0];
    buf[off + 1] = b[1];
    buf[off + 2] = b[2];
    buf[off + 3] = b[3];
}

#[inline]
fn write_le_i32(buf: &mut [u8], off: usize, v: i32) {
    let b = v.to_le_bytes();
    buf[off] = b[0];
    buf[off + 1] = b[1];
    buf[off + 2] = b[2];
    buf[off + 3] = b[3];
}

#[no_mangle]
pub extern "C" fn sheep_batch_row_stride(width: u32) -> u32 {
    checked_min_stride(width).unwrap_or(0)
}

#[no_mangle]
pub unsafe extern "C" fn sheep_batch_parse_bmp_header(
    hdr: *const u8,
    hdr_len: u32,
    file_len: u32,
    out_width: *mut u32,
    out_height: *mut u32,
    out_stride: *mut u32,
    out_pixel_offset: *mut u32,
    out_top_down: *mut u8,
) -> i32 {
    if hdr.is_null()
        || out_width.is_null()
        || out_height.is_null()
        || out_stride.is_null()
        || out_pixel_offset.is_null()
        || out_top_down.is_null()
    {
        return BATCH_ERR_BUF;
    }
    if hdr_len < BATCH_BMP_HEADER_SIZE || file_len < BATCH_BMP_HEADER_SIZE {
        return BATCH_ERR_BMP;
    }
    let slice = core::slice::from_raw_parts(hdr, hdr_len as usize);
    if slice[0] != b'B' || slice[1] != b'M' {
        return BATCH_ERR_BMP;
    }
    let bf_size = read_le_u32(slice, 2);
    let pixel_offset = read_le_u32(slice, 10);
    let dib_size = read_le_u32(slice, 14);
    let raw_w = read_le_i32(slice, 18);
    let raw_h = read_le_i32(slice, 22);
    let planes = read_le_u16(slice, 26);
    let bpp = read_le_u16(slice, 28);
    let compression = read_le_u32(slice, 30);

    if dib_size < 40
        || pixel_offset < BATCH_BMP_HEADER_SIZE
        || pixel_offset > file_len
        || bf_size < pixel_offset
        || bf_size > file_len
    {
        return BATCH_ERR_BMP;
    }
    if planes != 1 || bpp != 24 || compression != 0 {
        return BATCH_ERR_BMP;
    }
    if raw_w <= 0 || raw_h == 0 || raw_h == i32::MIN {
        return BATCH_ERR_DIMS;
    }
    let width = raw_w as u32;
    let top_down = if raw_h < 0 { 1u8 } else { 0u8 };
    let height = raw_h.unsigned_abs();
    if width > BATCH_MAX_DIM || height > BATCH_MAX_DIM {
        return BATCH_ERR_DIMS;
    }
    let stride = match checked_min_stride(width) {
        Some(s) => s,
        None => return BATCH_ERR_DIMS,
    };
    let pixel_bytes = match stride.checked_mul(height) {
        Some(n) if n <= BATCH_MAX_IMAGE_BYTES => n,
        _ => return BATCH_ERR_DIMS,
    };
    let total_needed = match pixel_offset.checked_add(pixel_bytes) {
        Some(t) if t <= file_len => t,
        _ => return BATCH_ERR_BMP,
    };
    let _ = total_needed;

    *out_width = width;
    *out_height = height;
    *out_stride = stride;
    *out_pixel_offset = pixel_offset;
    *out_top_down = top_down;
    BATCH_OK
}

#[no_mangle]
pub unsafe extern "C" fn sheep_batch_write_bmp_header(
    out_hdr: *mut u8,
    out_cap: u32,
    width: u32,
    height: u32,
    top_down: u8,
    out_file_size: *mut u32,
) -> i32 {
    if out_hdr.is_null() || out_file_size.is_null() {
        return BATCH_ERR_BUF;
    }
    if out_cap < BATCH_BMP_HEADER_SIZE {
        return BATCH_ERR_BUF;
    }
    if width == 0 || height == 0 || width > BATCH_MAX_DIM || height > BATCH_MAX_DIM {
        return BATCH_ERR_DIMS;
    }
    let stride = match checked_min_stride(width) {
        Some(s) => s,
        None => return BATCH_ERR_DIMS,
    };
    let pixel_bytes = match stride.checked_mul(height) {
        Some(n) if n <= BATCH_MAX_IMAGE_BYTES => n,
        _ => return BATCH_ERR_DIMS,
    };
    let file_size = match BATCH_BMP_HEADER_SIZE.checked_add(pixel_bytes) {
        Some(t) => t,
        None => return BATCH_ERR_DIMS,
    };

    let buf = core::slice::from_raw_parts_mut(out_hdr, out_cap as usize);
    for b in &mut buf[..BATCH_BMP_HEADER_SIZE as usize] {
        *b = 0;
    }
    buf[0] = b'B';
    buf[1] = b'M';
    write_le_u32(buf, 2, file_size);
    write_le_u32(buf, 10, BATCH_BMP_HEADER_SIZE);
    write_le_u32(buf, 14, 40);
    write_le_i32(buf, 18, width as i32);
    let signed_h = if top_down != 0 {
        -(height as i32)
    } else {
        height as i32
    };
    write_le_i32(buf, 22, signed_h);
    write_le_u16(buf, 26, 1);
    write_le_u16(buf, 28, 24);
    write_le_u32(buf, 30, 0);
    write_le_u32(buf, 34, pixel_bytes);
    write_le_u32(buf, 38, 2835);
    write_le_u32(buf, 42, 2835);

    *out_file_size = file_size;
    BATCH_OK
}

#[no_mangle]
pub unsafe extern "C" fn sheep_batch_filter_tile(
    src_tile: *const u8,
    src_tile_len: u32,
    dst_tile: *mut u8,
    dst_tile_len: u32,
    width: u32,
    tile_rows: u32,
    stride: u32,
) -> i32 {
    if src_tile.is_null() || dst_tile.is_null() {
        return BATCH_ERR_BUF;
    }
    if width == 0 || tile_rows == 0 || width > BATCH_MAX_DIM || tile_rows > BATCH_MAX_DIM {
        return BATCH_ERR_DIMS;
    }
    let min_stride = match checked_min_stride(width) {
        Some(s) => s,
        None => return BATCH_ERR_DIMS,
    };
    if stride < min_stride || (stride & 3) != 0 {
        return BATCH_ERR_STRIDE;
    }
    let tile_bytes = match stride.checked_mul(tile_rows) {
        Some(n) if n <= BATCH_MAX_IMAGE_BYTES => n,
        _ => return BATCH_ERR_DIMS,
    };
    if src_tile_len < tile_bytes || dst_tile_len < tile_bytes {
        return BATCH_ERR_BUF;
    }
    // Enforce disjoint caller tile slices before constructing &mut [u8] so
    // concurrent tile workers never alias any byte of another worker's slice.
    let src_addr = src_tile as usize;
    let dst_addr = dst_tile as usize;
    let span = tile_bytes as usize;
    if src_addr < dst_addr.saturating_add(span) && dst_addr < src_addr.saturating_add(span) {
        return BATCH_ERR_BUF;
    }

    let src_slice = core::slice::from_raw_parts(src_tile, span);
    let dst_slice = core::slice::from_raw_parts_mut(dst_tile, span);

    let w_usize = width as usize;
    let stride_usize = stride as usize;
    let row_pixel_bytes = w_usize * 3;

    let mut y = 0u32;
    while y < tile_rows {
        let row_off = (y as usize) * stride_usize;
        let src_row = &src_slice[row_off..row_off + stride_usize];
        let dst_row = &mut dst_slice[row_off..row_off + stride_usize];

        let mut x = 0usize;
        while x < w_usize {
            let x_prev = x.saturating_sub(1);
            let x_next = if x + 1 < w_usize { x + 1 } else { w_usize - 1 };

            let p0 = x_prev * 3;
            let p1 = x * 3;
            let p2 = x_next * 3;

            let b = ((src_row[p0] as u32)
                + 6 * (src_row[p1] as u32)
                + (src_row[p2] as u32)
                + 4)
                >> 3;
            let g = ((src_row[p0 + 1] as u32)
                + 6 * (src_row[p1 + 1] as u32)
                + (src_row[p2 + 1] as u32)
                + 4)
                >> 3;
            let r = ((src_row[p0 + 2] as u32)
                + 6 * (src_row[p1 + 2] as u32)
                + (src_row[p2 + 2] as u32)
                + 4)
                >> 3;

            let r_out = ((r * 196 + g * 118 + b * 48 + 128) >> 8).min(255) as u8;
            let g_out = ((r * 84 + g * 168 + b * 42 + 128) >> 8).min(255) as u8;
            let b_out = ((r * 52 + g * 98 + b * 112 + 128) >> 8).min(255) as u8;

            dst_row[p1] = b_out;
            dst_row[p1 + 1] = g_out;
            dst_row[p1 + 2] = r_out;
            x += 1;
        }

        // Explicitly zero every padded row-tail byte.
        let mut pad = row_pixel_bytes;
        while pad < stride_usize {
            dst_row[pad] = 0;
            pad += 1;
        }
        y += 1;
    }

    BATCH_OK
}

#[no_mangle]
pub unsafe extern "C" fn sheep_batch_crc32(buf: *const u8, len: u32) -> u32 {
    if buf.is_null() {
        return 0;
    }
    let slice = core::slice::from_raw_parts(buf, len as usize);
    let mut crc: u32 = 0xFFFF_FFFF;
    let mut i = 0usize;
    while i < slice.len() {
        crc ^= slice[i] as u32;
        let mut b = 0u32;
        while b < 8 {
            let mask = (crc & 1).wrapping_neg();
            crc = (crc >> 1) ^ (0xEDB8_8320u32 & mask);
            b += 1;
        }
        i += 1;
    }
    !crc
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn stride_and_header_validation() {
        assert_eq!(sheep_batch_row_stride(0), 0);
        assert_eq!(sheep_batch_row_stride(1), 4);
        assert_eq!(sheep_batch_row_stride(3), 12);
        assert_eq!(sheep_batch_row_stride(5), 16);
        assert_eq!(sheep_batch_row_stride(17), 52);
        assert_eq!(sheep_batch_row_stride(63), 192);
        assert_eq!(sheep_batch_row_stride(2049), 0);

        unsafe {
            let mut hdr = [0u8; 54];
            let mut fsz = 0u32;
            assert_eq!(sheep_batch_write_bmp_header(hdr.as_mut_ptr(), 54, 5, 7, 0, &mut fsz), BATCH_OK);
            assert_eq!(fsz, 54 + 16 * 7);

            let (mut w, mut h, mut s, mut off, mut td) = (0u32, 0u32, 0u32, 0u32, 0u8);
            assert_eq!(
                sheep_batch_parse_bmp_header(
                    hdr.as_ptr(),
                    54,
                    fsz,
                    &mut w,
                    &mut h,
                    &mut s,
                    &mut off,
                    &mut td
                ),
                BATCH_OK
            );
            assert_eq!((w, h, s, off, td), (5, 7, 16, 54, 0));
        }
    }

    #[test]
    fn tile_splitting_and_row_tail_zeroing() {
        unsafe {
            let w = 5u32;
            let h = 6u32;
            let stride = sheep_batch_row_stride(w);
            let len = (stride * h) as usize;
            let mut src = [0u8; 16 * 6];
            for (i, b) in src.iter_mut().enumerate() {
                *b = ((i * 29 + 7) & 0xFF) as u8;
            }
            let mut full = [0xAAu8; 16 * 6];
            let mut tiled = [0xAAu8; 16 * 6];

            assert_eq!(
                sheep_batch_filter_tile(src.as_ptr(), len as u32, full.as_mut_ptr(), len as u32, w, h, stride),
                BATCH_OK
            );
            let splits = [(0u32, 2u32), (2u32, 5u32), (5u32, 6u32)];
            for &(ys, ye) in &splits {
                let off = (ys * stride) as usize;
                let rows = ye - ys;
                let bytes = (rows * stride) as usize;
                assert_eq!(
                    sheep_batch_filter_tile(
                        src.as_ptr().add(off),
                        bytes as u32,
                        tiled.as_mut_ptr().add(off),
                        bytes as u32,
                        w,
                        rows,
                        stride,
                    ),
                    BATCH_OK
                );
            }
            assert_eq!(full, tiled);
            for y in 0..h as usize {
                assert_eq!(tiled[y * stride as usize + 15], 0);
            }

            // Prove tile filter never writes outside its exact [0 .. rows*stride) slice.
            let mut guarded = [0x5Au8; 16 + 16 * 2 + 16];
            assert_eq!(
                sheep_batch_filter_tile(
                    src.as_ptr().add(16),
                    32,
                    guarded.as_mut_ptr().add(16),
                    32,
                    w,
                    2,
                    stride,
                ),
                BATCH_OK
            );
            assert!(guarded[..16].iter().all(|&b| b == 0x5A));
            assert!(guarded[48..].iter().all(|&b| b == 0x5A));
        }
    }

    #[test]
    fn rejects_invalid_dims_stride_and_overlap() {
        unsafe {
            let mut buf = [0u8; 64];
            let src = [0u8; 64];
            assert_eq!(sheep_batch_filter_tile(src.as_ptr(), 64, buf.as_mut_ptr(), 64, 0, 2, 4), BATCH_ERR_DIMS);
            assert_eq!(sheep_batch_filter_tile(src.as_ptr(), 64, buf.as_mut_ptr(), 64, 5, 0, 16), BATCH_ERR_DIMS);
            assert_eq!(sheep_batch_filter_tile(src.as_ptr(), 64, buf.as_mut_ptr(), 64, 5, 2, 12), BATCH_ERR_STRIDE);
            assert_eq!(sheep_batch_filter_tile(src.as_ptr(), 64, buf.as_mut_ptr(), 64, 5, 2, 17), BATCH_ERR_STRIDE);
            assert_eq!(sheep_batch_filter_tile(src.as_ptr(), 31, buf.as_mut_ptr(), 64, 5, 2, 16), BATCH_ERR_BUF);
            assert_eq!(sheep_batch_filter_tile(buf.as_ptr(), 64, buf.as_mut_ptr(), 64, 5, 2, 16), BATCH_ERR_BUF);
        }
    }
}
