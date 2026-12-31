/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * Host unit & differential test suite for SheepBatchImage (#49):
 *   - Bit-for-bit Rust vs C reference parity across odd widths (1, 3, 5, 7, 17, 63)
 *     and padded rows (verifying zeroed row-tail bytes).
 *   - Multi-tile parity across tile counts 1, 2, 4, 7, 16.
 *   - Invalid dimension, stride, BMP header, overlap, and OOM refusal checks.
 *   - 100-cancellation + out-of-order stale job_id + quit-during-work drain stress test.
 *   - Workers that reply normally, never, twice, or too late, and tasks that never end.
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

void sheep_batch_abort(void)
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
                int replied = kBatchJobPending, ended = kBatchJobPending;
                if (batch_engine_on_completion(&eng, t->job_id, t->tile_idx, rc, &replied) != BATCH_OK ||
                    batch_engine_on_termination(&eng, t->job_id, t->tile_idx, 0, &ended) != BATCH_OK) {
                    free(src); free(rust_dst); free(c_dst);
                    return 1;
                }
                if (replied != kBatchJobPending ||
                    ended != ((k + 1u == eng.tiles_total) ? kBatchJobReady : kBatchJobPending)) {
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

        /* Late replies change nothing. Only the end of every task frees the buffers. */
        for (uint32_t t = eng.tiles_total; t > ((iter & 1u) ? 1u : 0u); --t) {
            int outcome = kBatchJobPending;
            if (batch_engine_on_completion(&eng, old_job, t - 1u, BATCH_OK, &outcome) != BATCH_OK || outcome) {
                free(src); free(dst);
                return 1;
            }
        }
        for (uint32_t t = eng.tiles_total; t > 0u; --t) {
            int outcome = kBatchJobPending;
            if (batch_engine_can_reclaim(&eng) ||
                batch_engine_on_termination(&eng, old_job, t - 1u, 0, &outcome) != BATCH_OK || outcome) {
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

static int test_oom_changed_input_and_collision(void)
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

    printf("[PASS] OOM refusal, scan/publish changed-input, and collision checks\n");
    return 0;
}

#define CHECK(cond) \
    do { \
        if (!(cond)) { \
            fprintf(stderr, "[FAIL] %s, line %d: %s\n", __func__, __LINE__, #cond); \
            return 1; \
        } \
    } while (0)

static uint8_t g_src[52 * 8], g_dst[52 * 8];

/* Plans four tiles, all running, and returns the job ID, or 0 if refused. */
static uint32_t start_job(BatchEngineState *eng)
{
    if (batch_engine_plan_tiles(eng, g_src, sizeof(g_src), g_dst, sizeof(g_dst),
                                17u, 8u, 52u, 4u) != BATCH_OK) {
        return 0u;
    }
    batch_engine_mark_dispatched(eng, eng->tiles_total);
    return eng->current_job_id;
}

static int reply(BatchEngineState *eng, uint32_t job, uint32_t tile)
{
    int outcome = 0;
    (void)batch_engine_on_completion(eng, job, tile, BATCH_OK, &outcome);
    return outcome;
}

static int end_task(BatchEngineState *eng, uint32_t job, uint32_t tile, int32_t status)
{
    int outcome = 0;
    (void)batch_engine_on_termination(eng, job, tile, status, &outcome);
    return outcome;
}

static int finish_normally(BatchEngineState *eng, uint32_t job)
{
    int outcome = 0;
    for (uint32_t i = 0u; i < 4u; ++i) {
        outcome |= reply(eng, job, i);
        outcome |= end_task(eng, job, i, 0);
    }
    return outcome;
}

static int test_normal_run(void)
{
    BatchEngineState eng;
    uint32_t job;
    batch_engine_init(&eng);
    job = start_job(&eng);
    CHECK(job != 0u);
    CHECK(finish_normally(&eng, job) == kBatchJobReady);
    CHECK(batch_engine_can_reclaim(&eng) && eng.jobs_failed == 0u);
    CHECK(start_job(&eng) == job + 1u);
    printf("[PASS] Normal run finishes and the next job starts\n");
    return 0;
}

/* Tile 2 ends without a reply. The other three finish. */
static int test_missing_reply(void)
{
    BatchEngineState eng;
    uint32_t job;
    int outcome = 0;
    batch_engine_init(&eng);
    job = start_job(&eng);
    for (uint32_t i = 0u; i < 4u; ++i) {
        if (i != 2u) {
            outcome |= reply(&eng, job, i);
        }
    }
    for (uint32_t i = 0u; i < 4u; ++i) {
        outcome |= end_task(&eng, job, i, 0);
    }
    CHECK(outcome != kBatchJobReady);
    CHECK(batch_engine_can_reclaim(&eng));
    CHECK(outcome == kBatchJobFailed && eng.last_error == BATCH_ERR_LOST);
    job = start_job(&eng);
    CHECK(job != 0u && finish_normally(&eng, job) == kBatchJobReady);
    printf("[PASS] Missing reply fails its job and the next job works\n");
    return 0;
}

/* Tile 0 replies twice while tile 3 is still running. */
static int test_repeated_reply(void)
{
    BatchEngineState eng;
    uint32_t job;
    int outcome = 0;
    batch_engine_init(&eng);
    job = start_job(&eng);
    outcome |= reply(&eng, job, 0u);
    outcome |= reply(&eng, job, 0u);
    outcome |= reply(&eng, job, 1u);
    outcome |= reply(&eng, job, 2u);
    CHECK(outcome == kBatchJobPending);
    CHECK(!batch_engine_can_reclaim(&eng));
    /* A repeated termination must not stand in for a missing one either. */
    outcome |= end_task(&eng, job, 0u, 0);
    outcome |= end_task(&eng, job, 0u, 0);
    outcome |= end_task(&eng, job, 1u, 0);
    outcome |= end_task(&eng, job, 2u, 0);
    CHECK(outcome == kBatchJobPending && eng.in_flight_tasks == 1u);
    outcome |= reply(&eng, job, 3u);
    outcome |= end_task(&eng, job, 3u, 0);
    CHECK(outcome == kBatchJobReady && eng.tiles_done == 4u);
    printf("[PASS] Repeated messages change nothing\n");
    return 0;
}

/* Messages from an earlier job arrive while the next one is running. */
static int test_late_reply(void)
{
    BatchEngineState eng;
    uint32_t old_job, job;
    int outcome = 0;
    batch_engine_init(&eng);
    old_job = start_job(&eng);
    batch_engine_begin_cancel(&eng);
    for (uint32_t i = 0u; i < 4u; ++i) {
        CHECK(start_job(&eng) == 0u);
        outcome |= end_task(&eng, old_job, i, 0);
    }
    job = start_job(&eng);
    CHECK(outcome == kBatchJobPending && job != 0u && job != old_job);
    outcome |= finish_normally(&eng, old_job);
    outcome |= reply(&eng, job, 4u);
    outcome |= end_task(&eng, job, 99u, 0);
    CHECK(outcome == kBatchJobPending && eng.in_flight_tasks == 4u && eng.tiles_done == 0u);
    CHECK(finish_normally(&eng, job) == kBatchJobReady);
    printf("[PASS] Late messages and unknown tiles change nothing\n");
    return 0;
}

static int test_panic_and_partial_start(void)
{
    BatchEngineState eng;
    uint32_t job;
    int outcome = 0;
    batch_engine_init(&eng);
    job = start_job(&eng);
    outcome |= end_task(&eng, job, 0u, BATCH_ERR_PANIC);
    CHECK(outcome == kBatchJobPending && !batch_engine_can_reclaim(&eng));
    for (uint32_t i = 1u; i < 4u; ++i) {
        outcome |= reply(&eng, job, i);
        outcome |= end_task(&eng, job, i, 0);
    }
    CHECK(outcome == kBatchJobFailed && eng.last_error == BATCH_ERR_PANIC);

    /* Only two of four workers could be started. */
    CHECK(batch_engine_plan_tiles(&eng, g_src, sizeof(g_src), g_dst, sizeof(g_dst),
                                  17u, 8u, 52u, 4u) == BATCH_OK);
    batch_engine_mark_dispatched(&eng, 2u);
    batch_engine_fail(&eng, BATCH_ERR_START);
    job = eng.current_job_id;
    CHECK(reply(&eng, job, 0u) == kBatchJobPending && end_task(&eng, job, 0u, 0) == kBatchJobPending);
    CHECK(reply(&eng, job, 1u) == kBatchJobPending && end_task(&eng, job, 1u, 0) == kBatchJobFailed);
    CHECK(eng.last_error == BATCH_ERR_START && eng.jobs_failed == 2u);
    CHECK(batch_engine_can_reclaim(&eng));
    printf("[PASS] A panic or a worker that never started fails only its job\n");
    return 0;
}

static int test_task_that_never_ends(void)
{
    enum { kLimit = 600 };
    BatchEngineState eng;
    uint32_t job, now = 0xFFFFFF00u; /* The tick count wraps during this test. */
    batch_engine_init(&eng);
    CHECK(!batch_engine_wait_expired(&eng, now, kLimit));
    job = start_job(&eng);
    for (uint32_t i = 0u; i < 4u; ++i) {
        (void)reply(&eng, job, i);
    }
    CHECK(!batch_engine_wait_expired(&eng, now, kLimit));
    now += kLimit - 1u;
    CHECK(!batch_engine_wait_expired(&eng, now, kLimit));
    /* Another task ending restarts the wait. */
    CHECK(end_task(&eng, job, 1u, 0) == kBatchJobPending);
    now += 1u;
    CHECK(!batch_engine_wait_expired(&eng, now, kLimit));
    now += kLimit;
    CHECK(batch_engine_wait_expired(&eng, now, kLimit));

    batch_engine_quarantine(&eng);
    CHECK(eng.last_error == BATCH_ERR_STUCK && eng.jobs_failed == 1u);
    CHECK(!batch_engine_wait_expired(&eng, now + kLimit, kLimit));
    /* Even if the tasks do end later, the buffers stay out of use. */
    for (uint32_t i = 0u; i < 4u; ++i) {
        CHECK(end_task(&eng, job, i, 0) == kBatchJobPending);
    }
    batch_engine_begin_cancel(&eng);
    CHECK(!batch_engine_can_reclaim(&eng) && start_job(&eng) == 0u);
    printf("[PASS] A task that never ends is set aside after the wait\n");
    return 0;
}

int main(void)
{
    /* Run every test, so one failure does not hide the rest. */
    int failed = test_rust_vs_c_parity() + test_invalid_inputs_rejected() +
                 test_100_cancellations_and_stale_drain() +
                 test_oom_changed_input_and_collision() + test_normal_run() +
                 test_missing_reply() + test_repeated_reply() + test_late_reply() +
                 test_panic_and_partial_start() + test_task_that_never_ends();
    if (failed != 0) {
        fprintf(stderr, "%d SheepBatchImage host test(s) failed\n", failed);
        return 1;
    }
    printf("All SheepBatchImage host tests passed\n");
    return 0;
}
