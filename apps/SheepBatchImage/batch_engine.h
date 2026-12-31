/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * Tile job scheduler shared by the Mac OS 9 app (MP tasks or Serial) and the
 * host tests.
 *
 * A worker normally sends two messages: its reply, then the termination
 * message that Mac OS sends when the task ends. Both are recorded on the tile
 * they name, never on a shared count, so a repeated message cannot stand in for
 * a missing one. The buffers belong to the workers until every started task
 * has ended. A reply alone is not enough, because the task still exists.
 */
#ifndef SHEEP_BATCH_ENGINE_H
#define SHEEP_BATCH_ENGINE_H

#include "sheep_batch_filter.h"

#include <stddef.h>
#include <stdint.h>
#include <string.h>

enum {
    kBatchMaxTiles = 16,
    kBatchDefaultWorkers = 4,
    BATCH_ERR_BUSY = -10,
    BATCH_ERR_CANCELLED = -11,
    BATCH_ERR_LOST = -12,  /* The task ended without replying. */
    BATCH_ERR_PANIC = -13, /* The filter panicked. Also the task's exit status. */
    BATCH_ERR_START = -14, /* Not every worker could be started. */
    BATCH_ERR_STUCK = -15  /* The task never ended. */
};

/* What the last termination message settled. */
enum {
    kBatchJobPending = 0,
    kBatchJobReady = 1, /* Every tile replied OK and every task has ended. */
    kBatchJobFailed = 2 /* See last_error. Every started task has ended. */
};

typedef struct BatchTileTask {
    uint32_t job_id;
    uint32_t tile_idx;
    const uint8_t *src;
    uint32_t src_len;
    uint8_t *dst;
    uint32_t dst_len;
    uint32_t width;
    uint32_t tile_rows;
    uint32_t stride;
    uint32_t y_start;
    uint32_t y_end;
    /* Application thread only. The worker must not write to this record. */
    int32_t status;
    uint8_t dispatched;
    uint8_t replied;
    uint8_t terminated;
} BatchTileTask;

typedef struct BatchEngineState {
    uint32_t current_job_id;
    uint32_t in_flight_tasks;
    uint32_t tiles_total;
    uint32_t tiles_done;
    uint32_t stale_discarded;
    uint32_t cancel_count;
    uint32_t jobs_completed;
    uint32_t jobs_failed;
    uint8_t active;
    uint8_t cancelling;
    uint8_t failed;
    uint8_t quarantined; /* Permanent: a task may still be using the buffers. */
    uint8_t wait_armed;
    uint32_t wait_since;
    uint32_t wait_seen; /* When batch_engine_wait_expired last looked. */
    uint32_t wait_in_flight;
    int32_t last_error;
    BatchTileTask tiles[kBatchMaxTiles];
} BatchEngineState;

static inline void batch_engine_init(BatchEngineState *eng)
{
    memset(eng, 0, sizeof(*eng));
}

static inline int batch_engine_can_reclaim(const BatchEngineState *eng)
{
    return (eng != NULL && eng->in_flight_tasks == 0u && !eng->quarantined) ? 1 : 0;
}

typedef struct BatchInputSnapshot {
    uint32_t vol;
    uint32_t par_id;
    uint32_t file_id;
    uint32_t len;
    uint32_t mtime;
    uint8_t valid;
} BatchInputSnapshot;

static inline int batch_snapshot_unchanged(
    const BatchInputSnapshot *snap,
    uint32_t vol,
    uint32_t par_id,
    uint32_t file_id,
    uint32_t len,
    uint32_t mtime)
{
    if (snap == NULL || !snap->valid || snap->file_id == 0u) {
        return 0;
    }
    return (snap->vol == vol && snap->par_id == par_id && snap->file_id == file_id &&
            snap->len == len && snap->mtime == mtime) ? 1 : 0;
}

static inline int batch_publish_gate(
    int dest_writable,
    int input_unchanged,
    int dest_exists)
{
    return (dest_writable && input_unchanged && !dest_exists) ? 1 : 0;
}

typedef void *(*BatchAllocFn)(unsigned long size, unsigned long align, void *ctx);
typedef void (*BatchFreeFn)(void *ptr, void *ctx);

static inline int batch_alloc_work_buffers(
    BatchAllocFn alloc_fn,
    BatchFreeFn free_fn,
    void *ctx,
    uint32_t buf_bytes,
    uint8_t **out_src,
    uint8_t **out_dst)
{
    uint8_t *s = NULL;
    uint8_t *d = NULL;
    if (alloc_fn == NULL || free_fn == NULL || out_src == NULL || out_dst == NULL || buf_bytes == 0u) {
        return 0;
    }
    s = (uint8_t *)alloc_fn((unsigned long)buf_bytes, 16UL, ctx);
    d = (s != NULL) ? (uint8_t *)alloc_fn((unsigned long)buf_bytes, 16UL, ctx) : NULL;
    if (s == NULL || d == NULL) {
        if (s != NULL) {
            free_fn(s, ctx);
        }
        if (d != NULL) {
            free_fn(d, ctx);
        }
        *out_src = NULL;
        *out_dst = NULL;
        return 0;
    }
    *out_src = s;
    *out_dst = d;
    return 1;
}

static inline int32_t batch_engine_plan_tiles(
    BatchEngineState *eng,
    const uint8_t *src,
    uint32_t src_len,
    uint8_t *dst,
    uint32_t dst_len,
    uint32_t width,
    uint32_t height,
    uint32_t stride,
    uint32_t requested_tiles)
{
    uint32_t ntiles, rows_per_tile, rem, y;

    if (eng == NULL || src == NULL || dst == NULL) {
        return BATCH_ERR_BUF;
    }
    if (!batch_engine_can_reclaim(eng) || eng->active != 0u) {
        return BATCH_ERR_BUSY;
    }
    if (width == 0u || height == 0u || width > BATCH_MAX_DIM || height > BATCH_MAX_DIM) {
        return BATCH_ERR_DIMS;
    }
    if (stride < sheep_batch_row_stride(width) || (stride & 3u) != 0u) {
        return BATCH_ERR_STRIDE;
    }
    if (height > (BATCH_MAX_IMAGE_BYTES / stride) ||
        src_len < stride * height || dst_len < stride * height) {
        return BATCH_ERR_BUF;
    }
    {
        uint32_t total_bytes = stride * height;
        uintptr_t s_addr = (uintptr_t)src;
        uintptr_t d_addr = (uintptr_t)dst;
        if (s_addr < d_addr + total_bytes && d_addr < s_addr + total_bytes) {
            return BATCH_ERR_BUF;
        }
    }

    ntiles = requested_tiles;
    if (ntiles == 0u) {
        ntiles = 1u;
    }
    if (ntiles > kBatchMaxTiles) {
        ntiles = kBatchMaxTiles;
    }
    if (ntiles > height) {
        ntiles = height;
    }

    ++eng->current_job_id;
    if (eng->current_job_id == 0u) {
        eng->current_job_id = 1u;
    }
    eng->tiles_total = ntiles;
    eng->tiles_done = 0u;
    eng->active = 1u;
    eng->cancelling = 0u;
    eng->failed = 0u;
    eng->last_error = BATCH_OK;

    rows_per_tile = height / ntiles;
    rem = height % ntiles;
    y = 0u;
    for (uint32_t i = 0u; i < ntiles; ++i) {
        uint32_t span = rows_per_tile + ((i < rem) ? 1u : 0u);
        uint32_t tile_off = y * stride;
        uint32_t tile_bytes = span * stride;
        BatchTileTask *t = &eng->tiles[i];
        t->job_id = eng->current_job_id;
        t->tile_idx = i;
        t->src = src + tile_off;
        t->src_len = tile_bytes;
        t->dst = dst + tile_off;
        t->dst_len = tile_bytes;
        t->width = width;
        t->tile_rows = span;
        t->stride = stride;
        t->y_start = y;
        t->y_end = y + span;
        t->status = BATCH_OK;
        t->dispatched = 0u;
        t->replied = 0u;
        t->terminated = 0u;
        y += span;
    }
    return BATCH_OK;
}

/* Records that the next `count` tiles, in order, now have a running task. */
static inline void batch_engine_mark_dispatched(BatchEngineState *eng, uint32_t count)
{
    if (eng == NULL) {
        return;
    }
    for (uint32_t i = 0u; i < eng->tiles_total && count > 0u; ++i) {
        if (!eng->tiles[i].dispatched) {
            eng->tiles[i].dispatched = 1u;
            ++eng->in_flight_tasks;
            --count;
        }
    }
    eng->wait_armed = 0u;
}

static inline void batch_engine_begin_cancel(BatchEngineState *eng)
{
    if (eng == NULL || eng->quarantined || (!eng->active && eng->in_flight_tasks == 0u)) {
        return;
    }
    eng->active = 0u;
    eng->failed = 0u;
    eng->cancelling = (eng->in_flight_tasks > 0u) ? 1u : 0u;
    eng->last_error = BATCH_ERR_CANCELLED;
    ++eng->cancel_count;
}

/* Gives up on the current job. Its tasks still have to end before reuse. */
static inline void batch_engine_fail(BatchEngineState *eng, int32_t status)
{
    if (eng != NULL && eng->active) {
        eng->active = 0u;
        eng->failed = 1u;
        eng->last_error = status;
        ++eng->jobs_failed;
    }
}

/* The started tile a message names, or NULL if it names none. Compares with the
   tile's own job ID, so a message from an earlier job never matches. */
static inline BatchTileTask *batch_engine_find(
    BatchEngineState *eng,
    uint32_t msg_job_id,
    uint32_t tile_idx)
{
    if (eng == NULL || eng->quarantined || tile_idx >= eng->tiles_total ||
        eng->tiles[tile_idx].job_id != msg_job_id || !eng->tiles[tile_idx].dispatched ||
        eng->tiles[tile_idx].terminated) {
        return NULL;
    }
    return &eng->tiles[tile_idx];
}

/* A worker's reply. It never settles the job and never frees a buffer. */
static inline int32_t batch_engine_on_completion(
    BatchEngineState *eng,
    uint32_t msg_job_id,
    uint32_t tile_idx,
    int32_t status,
    int *out_outcome)
{
    BatchTileTask *t;
    if (out_outcome != NULL) {
        *out_outcome = kBatchJobPending;
    }
    if (eng == NULL) {
        return BATCH_ERR_BUF;
    }
    t = batch_engine_find(eng, msg_job_id, tile_idx);
    if (t == NULL || t->replied) {
        ++eng->stale_discarded;
        return BATCH_OK;
    }
    t->replied = 1u;
    t->status = status;
    if (!eng->active) {
        ++eng->stale_discarded;
    } else if (status != BATCH_OK) {
        batch_engine_fail(eng, status);
    } else {
        ++eng->tiles_done;
    }
    return BATCH_OK;
}

/* The task has ended and can no longer touch its buffers. `status` is its exit
   status. Reports an outcome once, when the last started task has ended. */
static inline int32_t batch_engine_on_termination(
    BatchEngineState *eng,
    uint32_t msg_job_id,
    uint32_t tile_idx,
    int32_t status,
    int *out_outcome)
{
    BatchTileTask *t;
    if (out_outcome != NULL) {
        *out_outcome = kBatchJobPending;
    }
    if (eng == NULL) {
        return BATCH_ERR_BUF;
    }
    t = batch_engine_find(eng, msg_job_id, tile_idx);
    if (t == NULL) {
        ++eng->stale_discarded;
        return BATCH_OK;
    }
    t->terminated = 1u;
    --eng->in_flight_tasks;
    if (!t->replied) {
        batch_engine_fail(eng, status == BATCH_ERR_PANIC ? BATCH_ERR_PANIC : BATCH_ERR_LOST);
    }
    if (eng->in_flight_tasks > 0u) {
        return BATCH_OK;
    }
    eng->cancelling = 0u;
    if (eng->failed) {
        eng->failed = 0u;
        if (out_outcome != NULL) {
            *out_outcome = kBatchJobFailed;
        }
    } else if (eng->active && eng->tiles_done == eng->tiles_total) {
        eng->active = 0u;
        if (out_outcome != NULL) {
            *out_outcome = kBatchJobReady;
        }
    }
    return BATCH_OK;
}

/* True once no task has ended for `limit` ticks while some still should. Read
   all waiting messages first, so a slow application is not taken for a stuck
   worker. Call it at every idle moment. After half the limit without a call the
   wait starts again, because the tick count may have jumped while nothing ran,
   as when the emulator is paused or the Mac sleeps. */
static inline int batch_engine_wait_expired(BatchEngineState *eng, uint32_t now, uint32_t limit)
{
    if (eng == NULL || eng->quarantined || eng->in_flight_tasks == 0u) {
        return 0;
    }
    if (!eng->wait_armed || eng->wait_in_flight != eng->in_flight_tasks ||
        (uint32_t)(now - eng->wait_seen) >= limit / 2u) {
        eng->wait_armed = 1u;
        eng->wait_since = now;
        eng->wait_seen = now;
        eng->wait_in_flight = eng->in_flight_tasks;
        return 0;
    }
    eng->wait_seen = now;
    return ((uint32_t)(now - eng->wait_since) >= limit) ? 1 : 0;
}

/* Sets the job aside for good. Its buffers and queue are never used again, and
   no later message changes that. */
static inline void batch_engine_quarantine(BatchEngineState *eng)
{
    if (eng != NULL && eng->in_flight_tasks > 0u && !eng->quarantined) {
        batch_engine_fail(eng, BATCH_ERR_STUCK);
        eng->cancelling = 0u;
        eng->failed = 0u;
        eng->quarantined = 1u;
        eng->last_error = BATCH_ERR_STUCK;
    }
}

#endif /* SHEEP_BATCH_ENGINE_H */
