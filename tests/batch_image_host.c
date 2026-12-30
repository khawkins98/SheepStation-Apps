/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * Host unit & differential test suite for SheepBatchImage (#49):
 *   - Bit-for-bit Rust vs C reference parity across odd widths (1, 3, 5, 7, 17, 63)
 *     and padded rows (verifying zeroed row-tail bytes).
 *   - Multi-tile parity across tile counts 1, 2, 4, 7, 16.
 *   - Invalid dimension, stride, BMP header, overlap, and OOM refusal checks.
 *   - 100-cancellation + out-of-order stale job_id + quit-during-work drain stress test.
 */
#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200112L
#endif

#include "sheep_batch_filter.h"
#include "batch_c_ref.h"
#include "batch_engine.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void sheep_rt_abort(void)
{
    abort();
}

void rust_eh_personality(void)
{
    abort();
}

static void fill_test_bmp(uint8_t *buf, uint32_t w, uint32_t h, uint8_t td,
                          uint32_t seed, uint32_t *out_len)
{
    uint32_t stride = sheep_batch_row_stride(w);
    uint32_t file_len = 0u;
    if (sheep_batch_write_bmp_header(buf, BATCH_BMP_HEADER_SIZE + stride * h,
                                     w, h, td, &file_len) != BATCH_OK) {
        fprintf(stderr, "sheep_batch_write_bmp_header failed\n");
        exit(1);
    }
    uint8_t *px = buf + BATCH_BMP_HEADER_SIZE;
    memset(px, 0x5E, (size_t)stride * (size_t)h);
    for (uint32_t y = 0u; y < h; ++y) {
        uint8_t *row = px + (size_t)y * (size_t)stride;
        for (uint32_t x = 0u; x < w; ++x) {
            uint32_t v = (x * 41u + y * 59u + seed * 17u);
            row[x * 3u + 0u] = (uint8_t)(v & 0xFFu);
            row[x * 3u + 1u] = (uint8_t)((v * 5u + 3u) & 0xFFu);
            row[x * 3u + 2u] = (uint8_t)((v * 11u ^ 0xA7u) & 0xFFu);
        }
    }
    *out_len = file_len;
}

static int test_rust_vs_c_parity(void)
{
    static const uint32_t kWidths[] = {1u, 3u, 5u, 7u, 17u, 63u, 64u};
    static const uint32_t kTileCounts[] = {1u, 2u, 4u, 7u, 16u};
    uint8_t *src = (uint8_t *)malloc(256u * 1024u);
    uint8_t *rust_dst = (uint8_t *)malloc(256u * 1024u);
    uint8_t *c_dst = (uint8_t *)malloc(256u * 1024u);

    if (!src || !rust_dst || !c_dst) {
        free(src); free(rust_dst); free(c_dst);
        return 1;
    }

    for (size_t wi = 0; wi < sizeof(kWidths) / sizeof(kWidths[0]); ++wi) {
        uint32_t w = kWidths[wi];
        uint32_t h = 23u + (uint32_t)wi;
        uint32_t stride = sheep_batch_row_stride(w);
        uint32_t flen = 0u;
        uint32_t rw = 0u, rh = 0u, rs = 0u, roff = 0u;
        uint8_t rtd = 0u;

        if (stride != batch_c_ref_row_stride(w)) {
            fprintf(stderr, "Stride mismatch for w=%lu\n", (unsigned long)w);
            free(src); free(rust_dst); free(c_dst);
            return 1;
        }
        fill_test_bmp(src, w, h, (uint8_t)(wi & 1u), (uint32_t)(wi + 5u), &flen);
        if (sheep_batch_parse_bmp_header(src, flen, flen, &rw, &rh, &rs, &roff, &rtd) != BATCH_OK ||
            rw != w || rh != h || rs != stride || roff != BATCH_BMP_HEADER_SIZE) {
            fprintf(stderr, "Rust BMP parse mismatch for w=%lu\n", (unsigned long)w);
            free(src); free(rust_dst); free(c_dst);
            return 1;
        }

        uint32_t c_len = 0u;
        if (batch_c_ref_write_bmp(c_dst, flen, w, h, rtd, &c_len) != BATCH_OK || c_len != flen ||
            batch_c_ref_filter_tile(src + roff, flen - roff,
                                    c_dst + BATCH_BMP_HEADER_SIZE, flen - roff,
                                    w, h, stride) != BATCH_OK) {
            free(src); free(rust_dst); free(c_dst);
            return 1;
        }

        for (size_t ti = 0; ti < sizeof(kTileCounts) / sizeof(kTileCounts[0]); ++ti) {
            BatchEngineState eng;
            uint32_t r_len = 0u;
            batch_engine_init(&eng);
            memset(rust_dst, 0xEE, flen);
            if (sheep_batch_write_bmp_header(rust_dst, flen, w, h, rtd, &r_len) != BATCH_OK || r_len != flen) {
                free(src); free(rust_dst); free(c_dst);
                return 1;
            }
            if (batch_engine_plan_tiles(&eng, src + roff, flen - roff,
                                        rust_dst + BATCH_BMP_HEADER_SIZE, flen - roff,
                                        w, h, stride, kTileCounts[ti]) != BATCH_OK) {
                free(src); free(rust_dst); free(c_dst);
                return 1;
            }
            /* Verify every tile gets strictly disjoint src/dst slices covering only its rows. */
            for (uint32_t k = 0u; k < eng.tiles_total; ++k) {
                BatchTileTask *t = &eng.tiles[k];
                uint32_t expect_rows = t->y_end - t->y_start;
                uint32_t expect_off = t->y_start * stride;
                uint32_t expect_bytes = expect_rows * stride;
                if (t->tile_rows != expect_rows ||
                    t->src != (src + roff + expect_off) || t->src_len != expect_bytes ||
                    t->dst != (rust_dst + BATCH_BMP_HEADER_SIZE + expect_off) ||
                    t->dst_len != expect_bytes) {
                    fprintf(stderr, "Tile slice alias/bounds error at tile=%lu\n", (unsigned long)k);
                    free(src); free(rust_dst); free(c_dst);
                    return 1;
                }
                if (k > 0u) {
                    const BatchTileTask *prev = &eng.tiles[k - 1u];
                    if (prev->dst + prev->dst_len != t->dst || prev->src + prev->src_len != t->src) {
                        fprintf(stderr, "Adjacent tile ranges not cleanly partitioned\n");
                        free(src); free(rust_dst); free(c_dst);
                        return 1;
                    }
                }
            }
            batch_engine_mark_dispatched(&eng, eng.tiles_total);
            for (uint32_t k = 0u; k < eng.tiles_total; ++k) {
                BatchTileTask *t = &eng.tiles[k];
                int32_t rc = sheep_batch_filter_tile(
                    t->src, t->src_len, t->dst, t->dst_len,
                    t->width, t->tile_rows, t->stride);
                int ready = 0;
                if (batch_engine_on_completion(&eng, t->job_id, t->tile_idx, rc, &ready) != BATCH_OK) {
                    free(src); free(rust_dst); free(c_dst);
                    return 1;
                }
                if ((k + 1u == eng.tiles_total) != (ready == 1)) {
                    free(src); free(rust_dst); free(c_dst);
                    return 1;
                }
            }
            if (memcmp(rust_dst, c_dst, flen) != 0 ||
                sheep_batch_crc32(rust_dst, flen) != batch_c_ref_crc32(c_dst, flen)) {
                fprintf(stderr, "Rust vs C byte mismatch at w=%lu tiles=%lu\n",
                        (unsigned long)w, (unsigned long)kTileCounts[ti]);
                free(src); free(rust_dst); free(c_dst);
                return 1;
            }
        }
    }
    free(src);
    free(rust_dst);
    free(c_dst);
    printf("[PASS] Rust vs C BMP parity across odd widths (1,3,5,7,17,63,64) and 5 tile splits\n");
    return 0;
}

static int test_invalid_inputs_rejected(void)
{
    uint8_t bad_hdr[64];
    uint8_t src[128], dst[128];
    uint32_t w = 0u, h = 0u, s = 0u, off = 0u;
    uint8_t td = 0u;

    memset(src, 0, sizeof(src));
    memset(dst, 0xCC, sizeof(dst));
    memset(bad_hdr, 0, sizeof(bad_hdr));
    if (sheep_batch_parse_bmp_header(bad_hdr, 54u, 54u, &w, &h, &s, &off, &td) != BATCH_ERR_BMP) {
        return 1;
    }
    /* Valid header then corrupt bpp=32, compression=1, truncated file_len */
    uint32_t flen = 0u;
    sheep_batch_write_bmp_header(bad_hdr, 54u, 5u, 2u, 0u, &flen);
    bad_hdr[28] = 32u;
    if (sheep_batch_parse_bmp_header(bad_hdr, 54u, flen, &w, &h, &s, &off, &td) != BATCH_ERR_BMP) {
        return 1;
    }
    bad_hdr[28] = 24u;
    bad_hdr[30] = 1u;
    if (sheep_batch_parse_bmp_header(bad_hdr, 54u, flen, &w, &h, &s, &off, &td) != BATCH_ERR_BMP) {
        return 1;
    }
    bad_hdr[30] = 0u;
    if (sheep_batch_parse_bmp_header(bad_hdr, 54u, flen - 1u, &w, &h, &s, &off, &td) != BATCH_ERR_BMP) {
        return 1;
    }

    if (sheep_batch_filter_tile(src, 128u, dst, 128u, 0u, 2u, 4u) != BATCH_ERR_DIMS ||
        sheep_batch_filter_tile(src, 128u, dst, 128u, 5u, 0u, 16u) != BATCH_ERR_DIMS ||
        sheep_batch_filter_tile(src, 128u, dst, 128u, 2049u, 2u, 6148u) != BATCH_ERR_DIMS ||
        sheep_batch_filter_tile(src, 128u, dst, 128u, 5u, 2u, 12u) != BATCH_ERR_STRIDE ||
        sheep_batch_filter_tile(src, 128u, dst, 128u, 5u, 2u, 17u) != BATCH_ERR_STRIDE ||
        sheep_batch_filter_tile(src, 16u, dst, 128u, 5u, 2u, 16u) != BATCH_ERR_BUF ||
        sheep_batch_filter_tile(dst, 128u, dst, 128u, 5u, 2u, 16u) != BATCH_ERR_BUF) {
        return 1;
    }
    /* Guard-byte slice isolation check: writing a middle tile leaves adjacent rows untouched. */
    {
        uint8_t guarded_dst[96];
        memset(guarded_dst, 0xA5, sizeof(guarded_dst));
        if (sheep_batch_filter_tile(src, 32u, guarded_dst + 32u, 32u, 5u, 2u, 16u) != BATCH_OK) {
            return 1;
        }
        for (size_t i = 0; i < 32u; ++i) {
            if (guarded_dst[i] != 0xA5u || guarded_dst[64u + i] != 0xA5u) {
                fprintf(stderr, "Tile filter touched bytes outside its disjoint slice!\n");
                return 1;
            }
        }
    }
    printf("[PASS] Invalid BMP headers, odd/unaligned strides, bad slices, and buffer overlaps rejected\n");
    return 0;
}

static int test_100_cancellations_and_stale_drain(void)
{
    uint32_t w = 17u, h = 16u;
    uint32_t stride = sheep_batch_row_stride(w);
    uint32_t px_len = stride * h;
    uint8_t *src = (uint8_t *)malloc(px_len);
    uint8_t *dst = (uint8_t *)malloc(px_len);
    BatchEngineState eng;

    if (!src || !dst) {
        free(src); free(dst);
        return 1;
    }
    for (uint32_t i = 0u; i < px_len; ++i) {
        src[i] = (uint8_t)((i * 23u + 11u) & 0xFFu);
    }
    batch_engine_init(&eng);

    for (unsigned iter = 0u; iter < 100u; ++iter) {
        uint32_t old_job;
        if (batch_engine_plan_tiles(&eng, src, px_len, dst, px_len, w, h, stride, 4u) != BATCH_OK) {
            free(src); free(dst);
            return 1;
        }
        old_job = eng.current_job_id;
        batch_engine_mark_dispatched(&eng, eng.tiles_total);

        /* Complete 1 tile before cancel on alternating iterations, then cancel mid-flight. */
        if (iter & 1u) {
            int ready = 0;
            if (batch_engine_on_completion(&eng, old_job, 0u, BATCH_OK, &ready) != BATCH_OK || ready) {
                free(src); free(dst);
                return 1;
            }
        }
        batch_engine_begin_cancel(&eng);
        if (batch_engine_can_reclaim(&eng) != 0) {
            fprintf(stderr, "Allowed buffer reclaim while in_flight_tasks=%lu\n",
                    (unsigned long)eng.in_flight_tasks);
            free(src); free(dst);
            return 1;
        }
        /* Refuse overlapping dispatch before drain completes. */
        if (batch_engine_plan_tiles(&eng, src, px_len, dst, px_len, w, h, stride, 4u) != BATCH_ERR_BUSY) {
            free(src); free(dst);
            return 1;
        }

        /* Drain remaining stale completions out of order. */
        for (uint32_t t = eng.tiles_total; t > ((iter & 1u) ? 1u : 0u); --t) {
            int ready = 0;
            if (batch_engine_on_completion(&eng, old_job, t - 1u, BATCH_OK, &ready) != BATCH_OK || ready) {
                free(src); free(dst);
                return 1;
            }
        }
        if (!batch_engine_can_reclaim(&eng) || eng.in_flight_tasks != 0u || eng.cancelling != 0u) {
            free(src); free(dst);
            return 1;
        }
    }

    if (eng.cancel_count != 100u || eng.stale_discarded < 300u) {
        fprintf(stderr, "Unexpected cancel=%lu stale=%lu\n",
                (unsigned long)eng.cancel_count, (unsigned long)eng.stale_discarded);
        free(src); free(dst);
        return 1;
    }

    free(src);
    free(dst);
    printf("[PASS] 100 cancellations + stale job_id out-of-order drain (cancels=%lu stale=%lu)\n",
           (unsigned long)eng.cancel_count, (unsigned long)eng.stale_discarded);
    return 0;
}

typedef struct TestBudgetAlloc {
    unsigned long budget;
    unsigned long used;
    unsigned long live_count;
} TestBudgetAlloc;

static void *test_budget_alloc(unsigned long size, unsigned long align, void *ctx)
{
    TestBudgetAlloc *a = (TestBudgetAlloc *)ctx;
    void *p;
    (void)align;
    if (a->used + size > a->budget) {
        return NULL;
    }
    p = malloc(size);
    if (p != NULL) {
        a->used += size;
        ++a->live_count;
    }
    return p;
}

static void test_budget_free(void *ptr, void *ctx)
{
    TestBudgetAlloc *a = (TestBudgetAlloc *)ctx;
    if (ptr != NULL) {
        free(ptr);
        if (a->live_count > 0UL) {
            --a->live_count;
        }
    }
}

static int test_oom_changed_input_collision_and_quit_drain(void)
{
    /* 1. OOM / low-memory pre-allocation refusal keeps existing live buffer intact. */
    {
        TestBudgetAlloc budget = { 700u * 1024u, 0UL, 0UL };
        uint8_t *live_guard = (uint8_t *)test_budget_alloc(64u * 1024u, 16UL, &budget);
        uint8_t *src = NULL;
        uint8_t *dst = NULL;
        if (live_guard == NULL) {
            return 1;
        }
        memset(live_guard, 0x7Cu, 64u * 1024u);
        if (batch_alloc_work_buffers(test_budget_alloc, test_budget_free, &budget,
                                     512u * 1024u, &src, &dst) != 0) {
            fprintf(stderr, "Expected OOM refusal when second 512 KiB buffer exceeds budget\n");
            free(live_guard);
            return 1;
        }
        if (src != NULL || dst != NULL || budget.live_count != 1UL) {
            fprintf(stderr, "Partial work buffer leaked after OOM refusal\n");
            free(live_guard);
            return 1;
        }
        for (size_t i = 0; i < 64u * 1024u; ++i) {
            if (live_guard[i] != 0x7Cu) {
                free(live_guard);
                return 1;
            }
        }
        test_budget_free(live_guard, &budget);
    }

    /* 2. Scan->read and read->publish changed-input + collision/locked-dest gates. */
    {
        BatchInputSnapshot snap = { 1u, 42u, 1001u, 4086u, 0x55551111u, 1u };
        if (!batch_snapshot_unchanged(&snap, 1u, 42u, 1001u, 4086u, 0x55551111u)) {
            return 1;
        }
        /* Scan->read or read->publish changes: mtime, length, file_id, folder, or volume. */
        if (batch_snapshot_unchanged(&snap, 1u, 42u, 1001u, 4086u, 0x55551112u) ||
            batch_snapshot_unchanged(&snap, 1u, 42u, 1001u, 4087u, 0x55551111u) ||
            batch_snapshot_unchanged(&snap, 1u, 42u, 1002u, 4086u, 0x55551111u) ||
            batch_snapshot_unchanged(&snap, 1u, 43u, 1001u, 4086u, 0x55551111u) ||
            batch_snapshot_unchanged(&snap, 2u, 42u, 1001u, 4086u, 0x55551111u)) {
            fprintf(stderr, "Changed-input snapshot failed to reject mutation\n");
            return 1;
        }
        /* Publish gate refuses locked dest, changed input, or existing destination collision. */
        if (!batch_publish_gate(1, 1, 0) ||
            batch_publish_gate(0, 1, 0) ||
            batch_publish_gate(1, 0, 0) ||
            batch_publish_gate(1, 1, 1)) {
            fprintf(stderr, "Publish gate failed collision/lock/source-change check\n");
            return 1;
        }
    }

    /* 3. Quit-during-work drain: quit_pending refuses new plan & blocks reclaim until drained. */
    {
        uint32_t w = 17u, h = 8u;
        uint32_t stride = sheep_batch_row_stride(w);
        uint32_t px_len = stride * h;
        uint8_t src[52 * 8], dst[52 * 8];
        BatchEngineState eng;
        uint32_t job_id;
        memset(src, 0x22, sizeof(src));
        batch_engine_init(&eng);

        if (batch_engine_plan_tiles(&eng, src, px_len, dst, px_len, w, h, stride, 4u) != BATCH_OK) {
            return 1;
        }
        job_id = eng.current_job_id;
        batch_engine_mark_dispatched(&eng, eng.tiles_total);

        eng.quit_pending = 1u;
        batch_engine_begin_cancel(&eng);
        if (batch_engine_can_reclaim(&eng) != 0) {
            fprintf(stderr, "Reclaim allowed during quit_pending with in-flight workers\n");
            return 1;
        }
        for (uint32_t t = 0u; t < eng.tiles_total; ++t) {
            int ready = 0;
            if (batch_engine_on_completion(&eng, job_id, t, BATCH_OK, &ready) != BATCH_OK || ready) {
                return 1;
            }
        }
        if (!batch_engine_can_reclaim(&eng) ||
            batch_engine_plan_tiles(&eng, src, px_len, dst, px_len, w, h, stride, 4u) != BATCH_ERR_BUSY) {
            fprintf(stderr, "Quit-pending drain or post-quit dispatch guard failed\n");
            return 1;
        }
    }

    printf("[PASS] OOM refusal, scan/publish changed-input, collision, and quit_pending drain checks\n");
    return 0;
}

int main(void)
{
    if (test_rust_vs_c_parity() != 0 ||
        test_invalid_inputs_rejected() != 0 ||
        test_100_cancellations_and_stale_drain() != 0 ||
        test_oom_changed_input_collision_and_quit_drain() != 0) {
        return 1;
    }
    printf("All SheepBatchImage host Rust-vs-C and cancellation drain tests passed\n");
    return 0;
}
