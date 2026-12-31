/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * Pure #![no_std] (core-only) tile filter C FFI for SheepBatchImage.
 * Accepts only caller-owned slices, explicit dimensions, and 4-byte-aligned
 * BGR24 stride; zero heap allocation, zero Toolbox calls, zero global state.
 */
#ifndef SHEEP_BATCH_FILTER_H
#define SHEEP_BATCH_FILTER_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum {
    BATCH_OK = 0,
    BATCH_ERR_DIMS = -1,
    BATCH_ERR_STRIDE = -2,
    BATCH_ERR_TILE = -3,
    BATCH_ERR_BUF = -4,
    BATCH_ERR_BMP = -5
};

enum {
    BATCH_MAX_DIM = 2048u,
    BATCH_BMP_HEADER_SIZE = 54u,
    BATCH_MAX_IMAGE_BYTES = 16u * 1024u * 1024u
};

uint32_t sheep_batch_row_stride(uint32_t width);

int32_t sheep_batch_parse_bmp_header(
    const uint8_t *hdr,
    uint32_t hdr_len,
    uint32_t file_len,
    uint32_t *out_width,
    uint32_t *out_height,
    uint32_t *out_stride,
    uint32_t *out_pixel_offset,
    uint8_t *out_top_down);

int32_t sheep_batch_write_bmp_header(
    uint8_t *out_hdr,
    uint32_t out_cap,
    uint32_t width,
    uint32_t height,
    uint8_t top_down,
    uint32_t *out_file_size);

int32_t sheep_batch_filter_tile(
    const uint8_t *src_tile,
    uint32_t src_tile_len,
    uint8_t *dst_tile,
    uint32_t dst_tile_len,
    uint32_t width,
    uint32_t tile_rows,
    uint32_t stride);

uint32_t sheep_batch_crc32(const uint8_t *buf, uint32_t len);

/* The caller must provide this. The filter calls it after a Rust panic, on
   whichever thread it was running, and expects it not to return. */
void sheep_batch_abort(void);

#ifdef __cplusplus
}
#endif

#endif /* SHEEP_BATCH_FILTER_H */
