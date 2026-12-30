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
    uint32_t height;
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
    if (eng->in_flight_tasks != 0u || eng->active != 0u) {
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
        BatchTileTask *t = &eng->tiles[i];
        t->job_id = eng->current_job_id;
        t->tile_idx = i;
        t->src = src;
        t->src_len = src_len;
        t->dst = dst;
        t->dst_len = dst_len;
        t->width = width;
        t->height = height;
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
