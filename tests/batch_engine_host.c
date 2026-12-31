/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * Tests for the tile scheduler of SheepBatchImage (batch_engine.h). They need no
 * Rust and no Mac OS 9, so `make test` runs them.
 *   - 100 cancellations with late and out-of-order messages.
 *   - Work buffer, changed-input and existing-output refusals.
 *   - Workers that reply normally, never, twice, too late or with an error.
 *   - Tasks that never end, and a clock that jumps.
 */
#include "batch_c_ref.h"
#include "batch_engine.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The application uses the Rust version. batch_image_host.c compares the two. */
uint32_t sheep_batch_row_stride(uint32_t width)
{
    return batch_c_ref_row_stride(width);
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

/* Plans four tiles. None is running yet. */
static int32_t plan_job(BatchEngineState *eng)
{
    return batch_engine_plan_tiles(eng, g_src, sizeof(g_src), g_dst, sizeof(g_dst),
                                   17u, 8u, 52u, 4u);
}

/* Starts all four tiles and returns the job ID, or 0 if refused. */
static uint32_t start_job(BatchEngineState *eng)
{
    if (plan_job(eng) != BATCH_OK) {
        return 0u;
    }
    batch_engine_mark_dispatched(eng, eng->tiles_total);
    return eng->current_job_id;
}

static int reply_with(BatchEngineState *eng, uint32_t job, uint32_t tile, int32_t status)
{
    int outcome = 0;
    (void)batch_engine_on_completion(eng, job, tile, status, &outcome);
    return outcome;
}

static int reply(BatchEngineState *eng, uint32_t job, uint32_t tile)
{
    return reply_with(eng, job, tile, BATCH_OK);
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
    CHECK(plan_job(&eng) == BATCH_OK);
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

/* A filter error in one tile fails the picture, although every worker replied. */
static int test_tile_error(void)
{
    BatchEngineState eng;
    uint32_t job;
    int outcome = 0;
    batch_engine_init(&eng);
    job = start_job(&eng);
    for (uint32_t i = 0u; i < 4u; ++i) {
        outcome |= reply_with(&eng, job, i, i == 1u ? BATCH_ERR_BUF : BATCH_OK);
        outcome |= end_task(&eng, job, i, 0);
    }
    CHECK(outcome == kBatchJobFailed && eng.last_error == BATCH_ERR_BUF);
    printf("[PASS] A tile error fails its job\n");
    return 0;
}

/* Serial mode starts one tile at a time, so nothing is running in between. */
static int test_one_tile_at_a_time(void)
{
    BatchEngineState eng;
    uint32_t job;
    batch_engine_init(&eng);
    CHECK(plan_job(&eng) == BATCH_OK);
    job = eng.current_job_id;
    for (uint32_t i = 0u; i < 4u; ++i) {
        CHECK(plan_job(&eng) == BATCH_ERR_BUSY);
        /* A message for a tile that has not started changes nothing. */
        CHECK(end_task(&eng, job, i, 0) == kBatchJobPending && eng.in_flight_tasks == 0u);
        batch_engine_mark_dispatched(&eng, 1u);
        CHECK(reply(&eng, job, i) == kBatchJobPending);
        CHECK(end_task(&eng, job, i, 0) == (i == 3u ? kBatchJobReady : kBatchJobPending));
    }
    printf("[PASS] One tile at a time is ready only after the last tile\n");
    return 0;
}

static int test_cancel_after_replies_or_failure(void)
{
    BatchEngineState eng;
    uint32_t job;
    batch_engine_init(&eng);
    job = start_job(&eng);
    for (uint32_t i = 0u; i < 4u; ++i) {
        CHECK(reply(&eng, job, i) == kBatchJobPending);
    }
    batch_engine_begin_cancel(&eng);
    for (uint32_t i = 0u; i < 4u; ++i) {
        CHECK(end_task(&eng, job, i, 0) == kBatchJobPending);
    }

    job = start_job(&eng);
    CHECK(end_task(&eng, job, 0u, 0) == kBatchJobPending); /* Failed: no reply. */
    batch_engine_begin_cancel(&eng);
    for (uint32_t i = 1u; i < 4u; ++i) {
        CHECK(end_task(&eng, job, i, 0) == kBatchJobPending);
    }
    CHECK(eng.last_error == BATCH_ERR_CANCELLED && batch_engine_can_reclaim(&eng));
    printf("[PASS] A cancelled job never becomes ready or failed\n");
    return 0;
}

/* The failure of a job that never started must not reach the next one. */
static int test_no_worker_started(void)
{
    BatchEngineState eng;
    uint32_t job;
    batch_engine_init(&eng);
    CHECK(plan_job(&eng) == BATCH_OK);
    batch_engine_fail(&eng, BATCH_ERR_START);
    CHECK(batch_engine_can_reclaim(&eng));
    job = start_job(&eng);
    CHECK(job != 0u && finish_normally(&eng, job) == kBatchJobReady);
    printf("[PASS] A job that could not start does not affect the next one\n");
    return 0;
}

/* A message can name any number. One past the tile records must not be followed,
   even if the memory there looks like a running tile of this job. */
static int test_tile_number_past_the_end(void)
{
    static struct {
        BatchEngineState eng;
        BatchTileTask beyond;
    } box;
    uint32_t job;
    batch_engine_init(&box.eng);
    job = start_job(&box.eng);
    box.beyond.job_id = job;
    box.beyond.dispatched = 1u;
    CHECK(end_task(&box.eng, job, kBatchMaxTiles, 0) == kBatchJobPending);
    CHECK(box.eng.in_flight_tasks == 4u && !box.beyond.terminated);
    printf("[PASS] A tile number past the end is ignored\n");
    return 0;
}

enum { kLimit = 600 };

/* Lets `ticks` pass with a check every 10, as idle time does. */
static int expires_within(BatchEngineState *eng, uint32_t *now, uint32_t ticks)
{
    for (uint32_t passed = 0u; passed < ticks; passed += 10u) {
        *now += 10u;
        if (batch_engine_wait_expired(eng, *now, kLimit)) {
            return 1;
        }
    }
    return 0;
}

static int test_new_job_gets_its_own_wait(void)
{
    BatchEngineState eng;
    uint32_t job, now = 0u;
    batch_engine_init(&eng);
    job = start_job(&eng);
    CHECK(!expires_within(&eng, &now, 500u));
    CHECK(finish_normally(&eng, job) == kBatchJobReady);
    CHECK(start_job(&eng) != 0u);
    CHECK(!expires_within(&eng, &now, 500u));
    CHECK(expires_within(&eng, &now, 200u));
    printf("[PASS] A new job does not inherit the wait of the last one\n");
    return 0;
}

/* The emulator was paused, or the Mac slept. The workers had no time to run, so
   the time that passed says nothing about them. */
static int test_clock_jump(void)
{
    BatchEngineState eng;
    uint32_t job, now = 1000u;
    batch_engine_init(&eng);
    job = start_job(&eng);
    CHECK(!expires_within(&eng, &now, 500u));
    now += 60u * 60u * 60u; /* One hour. */
    CHECK(!batch_engine_wait_expired(&eng, now, kLimit));
    CHECK(!expires_within(&eng, &now, 500u));
    /* A worker that is really stuck still runs out of time afterwards. */
    CHECK(expires_within(&eng, &now, 200u));
    CHECK(finish_normally(&eng, job) == kBatchJobReady);
    printf("[PASS] A jump of the clock starts the wait again\n");
    return 0;
}

static int test_task_that_never_ends(void)
{
    BatchEngineState eng;
    uint32_t job, now = 0xFFFFFF00u; /* The tick count wraps during this test. */
    batch_engine_init(&eng);
    CHECK(!batch_engine_wait_expired(&eng, now, kLimit));
    batch_engine_quarantine(&eng); /* Nothing is running, so nothing to set aside. */
    CHECK(batch_engine_can_reclaim(&eng));
    job = start_job(&eng);
    for (uint32_t i = 0u; i < 4u; ++i) {
        (void)reply(&eng, job, i);
    }
    CHECK(!batch_engine_wait_expired(&eng, now, kLimit));
    CHECK(!expires_within(&eng, &now, kLimit - 10u));
    now += 9u;
    CHECK(!batch_engine_wait_expired(&eng, now, kLimit));
    /* Another task ending restarts the wait. */
    CHECK(end_task(&eng, job, 1u, 0) == kBatchJobPending);
    now += 1u;
    CHECK(!batch_engine_wait_expired(&eng, now, kLimit));
    CHECK(!expires_within(&eng, &now, kLimit - 10u));
    now += 9u;
    CHECK(!batch_engine_wait_expired(&eng, now, kLimit));
    now += 1u;
    CHECK(batch_engine_wait_expired(&eng, now, kLimit));

    batch_engine_quarantine(&eng);
    CHECK(eng.last_error == BATCH_ERR_STUCK && eng.jobs_failed == 1u);
    CHECK(!expires_within(&eng, &now, 2u * kLimit));
    /* Even if the tasks do end later, the buffers stay out of use. */
    for (uint32_t i = 0u; i < 4u; ++i) {
        CHECK(end_task(&eng, job, i, 0) == kBatchJobPending);
    }
    CHECK(eng.in_flight_tasks == 3u);
    batch_engine_begin_cancel(&eng);
    CHECK(eng.last_error == BATCH_ERR_STUCK && !eng.cancelling);
    CHECK(!batch_engine_can_reclaim(&eng) && start_job(&eng) == 0u);

    /* The same after Cancel: a job that is set aside is no longer cancelling. */
    batch_engine_init(&eng);
    CHECK(start_job(&eng) != 0u);
    batch_engine_begin_cancel(&eng);
    batch_engine_quarantine(&eng);
    CHECK(!eng.cancelling && eng.last_error == BATCH_ERR_STUCK);
    printf("[PASS] A task that never ends is set aside after the wait\n");
    return 0;
}

int main(void)
{
    /* Run every test, so one failure does not hide the rest. */
    int failed = test_100_cancellations_and_stale_drain() +
                 test_oom_changed_input_and_collision() + test_normal_run() +
                 test_missing_reply() + test_repeated_reply() + test_late_reply() +
                 test_panic_and_partial_start() + test_tile_error() +
                 test_one_tile_at_a_time() + test_cancel_after_replies_or_failure() +
                 test_no_worker_started() + test_tile_number_past_the_end() +
                 test_new_job_gets_its_own_wait() + test_clock_jump() +
                 test_task_that_never_ends();
    if (failed != 0) {
        fprintf(stderr, "%d batch engine test(s) failed\n", failed);
        return 1;
    }
    printf("All batch engine tests passed\n");
    return 0;
}
