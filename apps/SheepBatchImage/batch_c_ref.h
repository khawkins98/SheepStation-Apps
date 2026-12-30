/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * Independent C11 reference implementation of the SheepBatchImage 24-bit BGR BMP
 * header validator/writer, deterministic integer 3-tap crisp + warm-sepia tile
 * filter, and IEEE CRC-32. Free of Rust, stdlib allocation, and Toolbox calls.
 */
#ifndef SHEEP_BATCH_C_REF_H
#define SHEEP_BATCH_C_REF_H

#include "sheep_batch_filter.h"

#include <stddef.h>
#include <stdint.h>
#include <string.h>

static inline uint16_t batch_c_read_le16(const uint8_t *p)
{
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static inline uint32_t batch_c_read_le32(const uint8_t *p)
{
    return (uint32_t)p[0]
           | ((uint32_t)p[1] << 8)
           | ((uint32_t)p[2] << 16)
           | ((uint32_t)p[3] << 24);
}

static inline void batch_c_write_le16(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)(v & 0xFFu);
    p[1] = (uint8_t)((v >> 8) & 0xFFu);
}

static inline void batch_c_write_le32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v & 0xFFu);
    p[1] = (uint8_t)((v >> 8) & 0xFFu);
    p[2] = (uint8_t)((v >> 16) & 0xFFu);
    p[3] = (uint8_t)((v >> 24) & 0xFFu);
}

static inline uint32_t batch_c_ref_row_stride(uint32_t width)
{
    uint32_t raw;
    if (width == 0u || width > BATCH_MAX_DIM) {
        return 0u;
    }
    raw = width * 3u;
    return (raw + 3u) & ~3u;
}

static inline int32_t batch_c_ref_parse_bmp(
    const uint8_t *hdr,
    uint32_t hdr_len,
    uint32_t file_len,
    uint32_t *out_width,
    uint32_t *out_height,
    uint32_t *out_stride,
    uint32_t *out_pixel_offset,
    uint8_t *out_top_down)
{
    uint32_t bf_size, pixel_offset, dib_size, compression, width, height, stride, pixel_bytes;
    int32_t raw_w, raw_h;
    uint16_t planes, bpp;
    uint8_t top_down;

    if (hdr == NULL || out_width == NULL || out_height == NULL || out_stride == NULL ||
        out_pixel_offset == NULL || out_top_down == NULL) {
        return BATCH_ERR_BUF;
    }
    if (hdr_len < BATCH_BMP_HEADER_SIZE || file_len < BATCH_BMP_HEADER_SIZE) {
        return BATCH_ERR_BMP;
    }
    if (hdr[0] != 'B' || hdr[1] != 'M') {
        return BATCH_ERR_BMP;
    }
    bf_size = batch_c_read_le32(hdr + 2);
    pixel_offset = batch_c_read_le32(hdr + 10);
    dib_size = batch_c_read_le32(hdr + 14);
    raw_w = (int32_t)batch_c_read_le32(hdr + 18);
    raw_h = (int32_t)batch_c_read_le32(hdr + 22);
    planes = batch_c_read_le16(hdr + 26);
    bpp = batch_c_read_le16(hdr + 28);
    compression = batch_c_read_le32(hdr + 30);

    if (dib_size < 40u || pixel_offset < BATCH_BMP_HEADER_SIZE || pixel_offset > file_len ||
        bf_size < pixel_offset || bf_size > file_len) {
        return BATCH_ERR_BMP;
    }
    if (planes != 1u || bpp != 24u || compression != 0u) {
        return BATCH_ERR_BMP;
    }
    if (raw_w <= 0 || raw_h == 0 || raw_h == INT32_MIN) {
        return BATCH_ERR_DIMS;
    }
    width = (uint32_t)raw_w;
    top_down = (raw_h < 0) ? 1u : 0u;
    height = (raw_h < 0) ? (uint32_t)(-(int64_t)raw_h) : (uint32_t)raw_h;
    if (width > BATCH_MAX_DIM || height > BATCH_MAX_DIM) {
        return BATCH_ERR_DIMS;
    }
    stride = batch_c_ref_row_stride(width);
    if (stride == 0u || height > (BATCH_MAX_IMAGE_BYTES / stride)) {
        return BATCH_ERR_DIMS;
    }
    pixel_bytes = stride * height;
    if (pixel_bytes > file_len - pixel_offset) {
        return BATCH_ERR_BMP;
    }

    *out_width = width;
    *out_height = height;
    *out_stride = stride;
    *out_pixel_offset = pixel_offset;
    *out_top_down = top_down;
    return BATCH_OK;
}

static inline int32_t batch_c_ref_write_bmp(
    uint8_t *out_hdr,
    uint32_t out_cap,
    uint32_t width,
    uint32_t height,
    uint8_t top_down,
    uint32_t *out_file_size)
{
    uint32_t stride, pixel_bytes, file_size;
    int32_t signed_h;

    if (out_hdr == NULL || out_file_size == NULL || out_cap < BATCH_BMP_HEADER_SIZE) {
        return BATCH_ERR_BUF;
    }
    if (width == 0u || height == 0u || width > BATCH_MAX_DIM || height > BATCH_MAX_DIM) {
        return BATCH_ERR_DIMS;
    }
    stride = batch_c_ref_row_stride(width);
    if (stride == 0u || height > (BATCH_MAX_IMAGE_BYTES / stride)) {
        return BATCH_ERR_DIMS;
    }
    pixel_bytes = stride * height;
    file_size = BATCH_BMP_HEADER_SIZE + pixel_bytes;

    memset(out_hdr, 0, BATCH_BMP_HEADER_SIZE);
    out_hdr[0] = 'B';
    out_hdr[1] = 'M';
    batch_c_write_le32(out_hdr + 2, file_size);
    batch_c_write_le32(out_hdr + 10, BATCH_BMP_HEADER_SIZE);
    batch_c_write_le32(out_hdr + 14, 40u);
    batch_c_write_le32(out_hdr + 18, width);
    signed_h = top_down ? -(int32_t)height : (int32_t)height;
    batch_c_write_le32(out_hdr + 22, (uint32_t)signed_h);
    batch_c_write_le16(out_hdr + 26, 1u);
    batch_c_write_le16(out_hdr + 28, 24u);
    batch_c_write_le32(out_hdr + 30, 0u);
    batch_c_write_le32(out_hdr + 34, pixel_bytes);
    batch_c_write_le32(out_hdr + 38, 2835u);
    batch_c_write_le32(out_hdr + 42, 2835u);

    *out_file_size = file_size;
    return BATCH_OK;
}

static inline int32_t batch_c_ref_filter_tile(
    const uint8_t *src,
    uint32_t src_len,
    uint8_t *dst,
    uint32_t dst_len,
    uint32_t width,
    uint32_t height,
    uint32_t stride,
    uint32_t y_start,
    uint32_t y_end)
{
    uint32_t min_stride, total_bytes, row_pixel_bytes;
    uintptr_t s_addr, d_addr;

    if (src == NULL || dst == NULL) {
        return BATCH_ERR_BUF;
    }
    if (width == 0u || height == 0u || width > BATCH_MAX_DIM || height > BATCH_MAX_DIM) {
        return BATCH_ERR_DIMS;
    }
    min_stride = batch_c_ref_row_stride(width);
    if (min_stride == 0u) {
        return BATCH_ERR_DIMS;
    }
    if (stride < min_stride || (stride & 3u) != 0u) {
        return BATCH_ERR_STRIDE;
    }
    if (y_start >= y_end || y_end > height) {
        return BATCH_ERR_TILE;
    }
    if (height > (BATCH_MAX_IMAGE_BYTES / stride)) {
        return BATCH_ERR_DIMS;
    }
    total_bytes = stride * height;
    if (src_len < total_bytes || dst_len < total_bytes) {
        return BATCH_ERR_BUF;
    }
    s_addr = (uintptr_t)src;
    d_addr = (uintptr_t)dst;
    if (s_addr < d_addr + total_bytes && d_addr < s_addr + total_bytes) {
        return BATCH_ERR_BUF;
    }

    row_pixel_bytes = width * 3u;
    for (uint32_t y = y_start; y < y_end; ++y) {
        const uint8_t *srow = src + (size_t)y * (size_t)stride;
        uint8_t *drow = dst + (size_t)y * (size_t)stride;
        for (uint32_t x = 0u; x < width; ++x) {
            uint32_t xp = (x > 0u) ? (x - 1u) : 0u;
            uint32_t xn = (x + 1u < width) ? (x + 1u) : (width - 1u);
            size_t p0 = (size_t)xp * 3u;
            size_t p1 = (size_t)x * 3u;
            size_t p2 = (size_t)xn * 3u;
            uint32_t b = ((uint32_t)srow[p0] + 6u * (uint32_t)srow[p1] + (uint32_t)srow[p2] + 4u) >> 3;
            uint32_t g = ((uint32_t)srow[p0 + 1] + 6u * (uint32_t)srow[p1 + 1] + (uint32_t)srow[p2 + 1] + 4u) >> 3;
            uint32_t r = ((uint32_t)srow[p0 + 2] + 6u * (uint32_t)srow[p1 + 2] + (uint32_t)srow[p2 + 2] + 4u) >> 3;

            uint32_t r_out = (r * 196u + g * 118u + b * 48u + 128u) >> 8;
            uint32_t g_out = (r * 84u + g * 168u + b * 42u + 128u) >> 8;
            uint32_t b_out = (r * 52u + g * 98u + b * 112u + 128u) >> 8;

            drow[p1] = (uint8_t)(b_out > 255u ? 255u : b_out);
            drow[p1 + 1] = (uint8_t)(g_out > 255u ? 255u : g_out);
            drow[p1 + 2] = (uint8_t)(r_out > 255u ? 255u : r_out);
        }
        for (uint32_t pad = row_pixel_bytes; pad < stride; ++pad) {
            drow[pad] = 0u;
        }
    }
    return BATCH_OK;
}

static inline uint32_t batch_c_ref_crc32(const uint8_t *buf, uint32_t len)
{
    uint32_t crc = 0xFFFFFFFFu;
    if (buf == NULL) {
        return 0u;
    }
    for (uint32_t i = 0u; i < len; ++i) {
        crc ^= (uint32_t)buf[i];
        for (unsigned b = 0u; b < 8u; ++b) {
            uint32_t mask = 0u - (crc & 1u);
            crc = (crc >> 1) ^ (0xEDB88320u & mask);
        }
    }
    return ~crc;
}

#endif /* SHEEP_BATCH_C_REF_H */
