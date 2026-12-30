/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * Deterministic batch tile job scheduler, monotonic job-ID cancellation, and
 * in-flight worker drain state machine. Used identically on Classic Mac OS 9
 * (MP tasks / Serial) and host unit tests.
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
    BATCH_ERR_CANCELLED = -11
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
    int32_t status;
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
    uint8_t quit_pending;
    int32_t last_error;
    BatchTileTask tiles[kBatchMaxTiles];
} BatchEngineState;

static inline void batch_engine_init(BatchEngineState *eng)
{
    memset(eng, 0, sizeof(*eng));
}

static inline int batch_engine_can_reclaim(const BatchEngineState *eng)
{
    return (eng != NULL && eng->in_flight_tasks == 0u) ? 1 : 0;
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
    if (eng->in_flight_tasks != 0u || eng->active != 0u || eng->quit_pending != 0u) {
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
        y += span;
    }
    return BATCH_OK;
}

static inline void batch_engine_mark_dispatched(BatchEngineState *eng, uint32_t count)
{
    if (eng != NULL) {
        eng->in_flight_tasks += count;
    }
}

static inline void batch_engine_begin_cancel(BatchEngineState *eng)
{
    if (eng == NULL) {
        return;
    }
    if (eng->active || eng->in_flight_tasks > 0u) {
        /* Increment current_job_id so any still-running worker completions become stale. */
        ++eng->current_job_id;
        if (eng->current_job_id == 0u) {
            eng->current_job_id = 1u;
        }
        eng->active = 0u;
        eng->cancelling = 1u;
        eng->last_error = BATCH_ERR_CANCELLED;
        ++eng->cancel_count;
    }
}

static inline int32_t batch_engine_on_completion(
    BatchEngineState *eng,
    uint32_t msg_job_id,
    uint32_t tile_idx,
    int32_t status,
    int *out_job_ready)
{
    if (out_job_ready != NULL) {
        *out_job_ready = 0;
    }
    if (eng == NULL) {
        return BATCH_ERR_BUF;
    }
    if (eng->in_flight_tasks > 0u) {
        --eng->in_flight_tasks;
    }
    if (eng->cancelling || !eng->active || msg_job_id != eng->current_job_id ||
        tile_idx >= eng->tiles_total) {
        ++eng->stale_discarded;
        if (eng->in_flight_tasks == 0u && eng->cancelling) {
            eng->cancelling = 0u;
        }
        return BATCH_OK;
    }
    if (status != BATCH_OK) {
        eng->last_error = status;
        ++eng->jobs_failed;
        /* Invalidate sibling tiles so remaining in-flight workers drain as stale. */
        ++eng->current_job_id;
        if (eng->current_job_id == 0u) {
            eng->current_job_id = 1u;
        }
        eng->active = 0u;
        eng->cancelling = (eng->in_flight_tasks > 0u) ? 1u : 0u;
        return status;
    }

    ++eng->tiles_done;
    if (eng->tiles_done == eng->tiles_total) {
        eng->active = 0u;
        if (out_job_ready != NULL) {
            *out_job_ready = 1;
        }
    }
    return BATCH_OK;
}

#endif /* SHEEP_BATCH_ENGINE_H */
