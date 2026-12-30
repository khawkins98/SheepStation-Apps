/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * Pure C11 reference oracle and deterministic BMP fixture generator/verifier
 * for SheepBatchImage (#49). Completely independent of Rust.
 */
#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200112L
#endif

#include "batch_c_ref.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void fill_deterministic_bmp(uint8_t *buf, uint32_t width, uint32_t height,
                                   uint8_t top_down, uint32_t seed, uint32_t *out_len)
{
    uint32_t stride = batch_c_ref_row_stride(width);
    uint32_t file_len = 0u;
    int32_t rc = batch_c_ref_write_bmp(buf, BATCH_BMP_HEADER_SIZE + stride * height,
                                       width, height, top_down, &file_len);
    if (rc != BATCH_OK) {
        fprintf(stderr, "batch_c_ref_write_bmp failed: %d\n", (int)rc);
        exit(1);
    }
    uint8_t *px = buf + BATCH_BMP_HEADER_SIZE;
    memset(px, 0xA5, (size_t)stride * (size_t)height);
    for (uint32_t y = 0u; y < height; ++y) {
        uint8_t *row = px + (size_t)y * (size_t)stride;
        for (uint32_t x = 0u; x < width; ++x) {
            uint32_t v = (x * 37u + y * 73u + seed * 19u);
            row[x * 3u + 0u] = (uint8_t)((v ^ 0x5Au) & 0xFFu);
            row[x * 3u + 1u] = (uint8_t)(((v * 3u) + 11u) & 0xFFu);
            row[x * 3u + 2u] = (uint8_t)(((v * 7u) ^ 0xC3u) & 0xFFu);
        }
    }
    *out_len = file_len;
}

static int run_self_test(void)
{
    static const uint32_t kOddWidths[] = {1u, 3u, 5u, 7u, 17u, 63u};
    uint8_t *src = (uint8_t *)malloc(256u * 1024u);
    uint8_t *dst = (uint8_t *)malloc(256u * 1024u);
    uint8_t *tiled = (uint8_t *)malloc(256u * 1024u);
    if (!src || !dst || !tiled) {
        free(src);
        free(dst);
        free(tiled);
        return 1;
    }

    for (size_t i = 0; i < sizeof(kOddWidths) / sizeof(kOddWidths[0]); ++i) {
        uint32_t w = kOddWidths[i];
        uint32_t h = 9u + (uint32_t)i * 2u;
        uint32_t stride = batch_c_ref_row_stride(w);
        uint32_t flen = 0u;
        uint32_t pw = 0u, ph = 0u, ps = 0u, poff = 0u;
        uint8_t ptd = 0u;

        fill_deterministic_bmp(src, w, h, (uint8_t)(i & 1u), (uint32_t)(i + 1u), &flen);
        if (batch_c_ref_parse_bmp(src, flen, flen, &pw, &ph, &ps, &poff, &ptd) != BATCH_OK ||
            pw != w || ph != h || ps != stride || poff != BATCH_BMP_HEADER_SIZE) {
            fprintf(stderr, "C ref parse failed for width=%lu\n", (unsigned long)w);
            free(src); free(dst); free(tiled);
            return 1;
        }
        memcpy(dst, src, BATCH_BMP_HEADER_SIZE);
        memcpy(tiled, src, BATCH_BMP_HEADER_SIZE);
        memset(dst + BATCH_BMP_HEADER_SIZE, 0xCC, (size_t)stride * (size_t)h);
        memset(tiled + BATCH_BMP_HEADER_SIZE, 0xDD, (size_t)stride * (size_t)h);

        if (batch_c_ref_filter_tile(src + poff, flen - poff,
                                    dst + BATCH_BMP_HEADER_SIZE, flen - poff,
                                    w, h, stride) != BATCH_OK) {
            free(src); free(dst); free(tiled);
            return 1;
        }
        uint32_t mid = h / 2u;
        uint32_t top_bytes = mid * stride;
        uint32_t bot_bytes = (h - mid) * stride;
        if (batch_c_ref_filter_tile(src + poff, top_bytes,
                                    tiled + BATCH_BMP_HEADER_SIZE, top_bytes,
                                    w, mid, stride) != BATCH_OK ||
            batch_c_ref_filter_tile(src + poff + top_bytes, bot_bytes,
                                    tiled + BATCH_BMP_HEADER_SIZE + top_bytes, bot_bytes,
                                    w, h - mid, stride) != BATCH_OK) {
            free(src); free(dst); free(tiled);
            return 1;
        }
        if (memcmp(dst, tiled, flen) != 0) {
            fprintf(stderr, "C ref tile parity mismatch for width=%lu\n", (unsigned long)w);
            free(src); free(dst); free(tiled);
            return 1;
        }
        for (uint32_t y = 0u; y < h; ++y) {
            const uint8_t *row = dst + BATCH_BMP_HEADER_SIZE + (size_t)y * (size_t)stride;
            for (uint32_t pad = w * 3u; pad < stride; ++pad) {
                if (row[pad] != 0u) {
                    fprintf(stderr, "Non-zero row padding byte at w=%lu y=%lu\n",
                            (unsigned long)w, (unsigned long)y);
                    free(src); free(dst); free(tiled);
                    return 1;
                }
            }
        }
    }

    printf("SheepBatchImage C11 reference oracle checks passed (6 odd widths)\n");
    free(src);
    free(dst);
    free(tiled);
    return 0;
}

static int filter_bmp_file(const char *in_path, const char *out_path)
{
    FILE *fi = fopen(in_path, "rb");
    uint8_t *src = NULL, *dst = NULL;
    long sz;
    uint32_t w = 0u, h = 0u, stride = 0u, poff = 0u, out_len = 0u;
    uint8_t td = 0u;
    FILE *fo = NULL;

    if (!fi) {
        fprintf(stderr, "Cannot open input %s\n", in_path);
        return 1;
    }
    fseek(fi, 0, SEEK_END);
    sz = ftell(fi);
    fseek(fi, 0, SEEK_SET);
    if (sz <= 0 || sz > 16L * 1024L * 1024L) {
        fclose(fi);
        return 2;
    }
    src = (uint8_t *)malloc((size_t)sz);
    dst = (uint8_t *)malloc((size_t)sz + 64u);
    if (!src || !dst) {
        fclose(fi); free(src); free(dst);
        return 3;
    }
    if (fread(src, 1, (size_t)sz, fi) != (size_t)sz) {
        fclose(fi); free(src); free(dst);
        return 4;
    }
    fclose(fi);

    if (batch_c_ref_parse_bmp(src, (uint32_t)sz, (uint32_t)sz,
                              &w, &h, &stride, &poff, &td) != BATCH_OK ||
        batch_c_ref_write_bmp(dst, (uint32_t)sz + 64u, w, h, td, &out_len) != BATCH_OK ||
        batch_c_ref_filter_tile(src + poff, (uint32_t)sz - poff,
                                dst + BATCH_BMP_HEADER_SIZE, out_len - BATCH_BMP_HEADER_SIZE,
                                w, h, stride) != BATCH_OK) {
        free(src); free(dst);
        return 5;
    }

    fo = fopen(out_path, "wb");
    if (!fo || fwrite(dst, 1, out_len, fo) != out_len) {
        if (fo) fclose(fo);
        free(src); free(dst);
        return 6;
    }
    fclose(fo);
    printf("FILTERED %s -> %s (%lux%lu crc=%08lx)\n",
           in_path, out_path, (unsigned long)w, (unsigned long)h,
           (unsigned long)batch_c_ref_crc32(dst, out_len));
    free(src);
    free(dst);
    return 0;
}

int main(int argc, char **argv)
{
    if (argc == 4 && strcmp(argv[1], "--filter") == 0) {
        return filter_bmp_file(argv[2], argv[3]);
    }
    return run_self_test();
}
