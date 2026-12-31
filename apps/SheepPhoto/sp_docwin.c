#include "sp_docwin.h"

#include <stdio.h>
#include <string.h>

#if !defined(SP_HOST_TEST)
#include <Multiverse.h>
#include "LabKit.h"
#include "LabSave.h"
#include "Platinum.h"

/* Explicitly declare proportional scrollbar API omitted from Multiversal headers. */
extern pascal void SetControlViewSize(ControlHandle theControl, LONGINT viewSize);
#endif

static const int kZoomTable[10] = {25, 33, 50, 67, 100, 150, 200, 300, 400, 800};

void sp_docwin_doc_to_view(const SpDocWindow *dw, int dx, int dy, int *out_vx, int *out_vy)
{
    int zoom = (dw && dw->zoom_pct > 0) ? dw->zoom_pct : 100;
    int sx = dw ? dw->scroll_x : 0;
    int sy = dw ? dw->scroll_y : 0;
    if (out_vx) *out_vx = (int)(((int64_t)(dx - sx) * zoom) / 100);
    if (out_vy) *out_vy = (int)(((int64_t)(dy - sy) * zoom) / 100);
}

void sp_docwin_view_to_doc(const SpDocWindow *dw, int vx, int vy, int *out_dx, int *out_dy)
{
    int zoom = (dw && dw->zoom_pct > 0) ? dw->zoom_pct : 100;
    int sx = dw ? dw->scroll_x : 0;
    int sy = dw ? dw->scroll_y : 0;
    if (out_dx) *out_dx = sx + (int)(((int64_t)vx * 100) / zoom);
    if (out_dy) *out_dy = sy + (int)(((int64_t)vy * 100) / zoom);
}

void sp_docwin_ruler_step(int zoom_pct, int *out_major_doc, int *out_minor_doc)
{
    /* Choose clean document-pixel tick intervals so labels (>= ~44px apart) never collide. */
    int major = 100, minor = 25;
    if (zoom_pct <= 25) {
        major = 250; minor = 50;
    } else if (zoom_pct <= 50) {
        major = 100; minor = 25;
    } else if (zoom_pct < 150) {
        major = 50;  minor = 10;
    } else if (zoom_pct < 300) {
        major = 50;  minor = 10;
    } else {
        major = 20;  minor = 5;
    }
    if (out_major_doc) *out_major_doc = major;
    if (out_minor_doc) *out_minor_doc = minor;
}

void sp_docwin_zoom_centered(SpDocWindow *dw, uint32_t doc_w, uint32_t doc_h,
                             int new_zoom_pct, int anchor_vx, int anchor_vy)
{
    int doc_ax = 0, doc_ay = 0;
    if (!dw || new_zoom_pct <= 0) return;
    sp_docwin_view_to_doc(dw, anchor_vx, anchor_vy, &doc_ax, &doc_ay);
    dw->zoom_pct = new_zoom_pct;
    dw->scroll_x = doc_ax - (int)(((int64_t)anchor_vx * 100) / new_zoom_pct);
    dw->scroll_y = doc_ay - (int)(((int64_t)anchor_vy * 100) / new_zoom_pct);
    sp_docwin_update_scroll_bounds(dw, doc_w, doc_h);
}

void sp_docwin_update_scroll_bounds(SpDocWindow *dw, uint32_t doc_w, uint32_t doc_h)
{
    int zoom, vis_doc_w, vis_doc_h;
    if (!dw) return;
    zoom = (dw->zoom_pct > 0) ? dw->zoom_pct : 100;
    vis_doc_w = (int)(((int64_t)dw->canvas_w * 100) / zoom);
    vis_doc_h = (int)(((int64_t)dw->canvas_h * 100) / zoom);
    dw->max_scroll_x = ((int)doc_w > vis_doc_w) ? ((int)doc_w - vis_doc_w) : 0;
    dw->max_scroll_y = ((int)doc_h > vis_doc_h) ? ((int)doc_h - vis_doc_h) : 0;
    sp_docwin_clamp_scroll(dw);
}

void sp_docwin_clamp_scroll(SpDocWindow *dw)
{
    if (!dw) return;
    if (dw->scroll_x < 0) dw->scroll_x = 0;
    if (dw->scroll_y < 0) dw->scroll_y = 0;
    if (dw->scroll_x > dw->max_scroll_x) dw->scroll_x = dw->max_scroll_x;
    if (dw->scroll_y > dw->max_scroll_y) dw->scroll_y = dw->max_scroll_y;
}

int sp_docwin_fit_zoom_pct(uint32_t doc_w, uint32_t doc_h, int canvas_w, int canvas_h)
{
    int i, best = 25;
    if (doc_w == 0 || doc_h == 0 || canvas_w <= 0 || canvas_h <= 0) return 100;
    for (i = 0; i < 10; ++i) {
        int z = kZoomTable[i];
        int64_t sw = ((int64_t)doc_w * z) / 100;
        int64_t sh = ((int64_t)doc_h * z) / 100;
        if (sw <= canvas_w && sh <= canvas_h) {
            best = z;
        }
    }
    return best;
}

/* Speedup #4: map zoom-out levels to integer engine scale divisor 1..16. */
void sp_docwin_view_scale(int zoom_pct, uint32_t *out_num, uint32_t *out_den)
{
    uint32_t den = 1u;
    if (zoom_pct <= 0) zoom_pct = 100;
    if (zoom_pct < 100) {
        den = (uint32_t)((100 + zoom_pct - 1) / zoom_pct);
        if (den < 1u) den = 1u;
        if (den > 16u) den = 16u;
    }
    if (out_num) *out_num = 1u;
    if (out_den) *out_den = den;
}

void sp_docwin_visible_doc_rect(const SpDocWindow *dw, uint32_t doc_w, uint32_t doc_h,
                                int32_t *out_x0, int32_t *out_y0,
                                int32_t *out_x1, int32_t *out_y1)
{
    int zoom, x0, y0, x1, y1;
    if (!dw) {
        if (out_x0) *out_x0 = 0;
        if (out_y0) *out_y0 = 0;
        if (out_x1) *out_x1 = 0;
        if (out_y1) *out_y1 = 0;
        return;
    }
    zoom = (dw->zoom_pct > 0) ? dw->zoom_pct : 100;
    x0 = dw->scroll_x;
    y0 = dw->scroll_y;
    x1 = x0 + (int)(((int64_t)dw->canvas_w * 100 + zoom - 1) / zoom);
    y1 = y0 + (int)(((int64_t)dw->canvas_h * 100 + zoom - 1) / zoom);
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > (int)doc_w) x1 = (int)doc_w;
    if (y1 > (int)doc_h) y1 = (int)doc_h;
    if (x1 < x0) x1 = x0;
    if (y1 < y0) y1 = y0;
    if (out_x0) *out_x0 = (int32_t)x0;
    if (out_y0) *out_y0 = (int32_t)y0;
    if (out_x1) *out_x1 = (int32_t)x1;
    if (out_y1) *out_y1 = (int32_t)y1;
}

/* Overflow-safe mapping from a scaled engine tile rect to the viewport-sized GWorld. */
int sp_docwin_tile_gworld_rect(const SpDocWindow *dw, const SpTileReq *tile,
                               int gw_w, int gw_h,
                               int32_t *out_gx, int32_t *out_gy,
                               int32_t *out_sx, int32_t *out_sy,
                               int32_t *out_cw, int32_t *out_ch)
{
    int64_t gx0, gy0, gx1, gy1, sx0, sy0;
    if (!dw || !tile || gw_w <= 0 || gw_h <= 0) return 0;
    if (tile->w == 0 || tile->h == 0) return 0;
    gx0 = (int64_t)tile->x - (int64_t)dw->gw_origin_x;
    gy0 = (int64_t)tile->y - (int64_t)dw->gw_origin_y;
    gx1 = gx0 + (int64_t)tile->w;
    gy1 = gy0 + (int64_t)tile->h;
    sx0 = 0;
    sy0 = 0;
    if (gx0 < 0) { sx0 = -gx0; gx0 = 0; }
    if (gy0 < 0) { sy0 = -gy0; gy0 = 0; }
    if (gx1 > gw_w) gx1 = gw_w;
    if (gy1 > gw_h) gy1 = gw_h;
    if (gx1 <= gx0 || gy1 <= gy0) return 0;
    if (gx0 >= gw_w || gy0 >= gw_h) return 0;
    if (gx1 - gx0 > gw_w - gx0 || gy1 - gy0 > gw_h - gy0) return 0;
    if (out_gx) *out_gx = (int32_t)gx0;
    if (out_gy) *out_gy = (int32_t)gy0;
    if (out_sx) *out_sx = (int32_t)sx0;
    if (out_sy) *out_sy = (int32_t)sy0;
    if (out_cw) *out_cw = (int32_t)(gx1 - gx0);
    if (out_ch) *out_ch = (int32_t)(gy1 - gy0);
    return 1;
}

/* Speedup #2: compute exact screen-space rect for a single arrived scaled engine tile. */
void sp_docwin_tile_screen_rect(const SpDocWindow *dw, const SpTileReq *tile,
                                SpRect *out_rect)
{
    int32_t sd, d0x, d0y, d1x, d1y;
    int x0, y0, x1, y1;
    if (!dw || !tile || !out_rect) return;
    sd = (dw->scale_den > 0u) ? (int32_t)dw->scale_den : 1;
    d0x = (int32_t)((int64_t)tile->x * sd);
    d0y = (int32_t)((int64_t)tile->y * sd);
    d1x = (int32_t)((int64_t)(tile->x + (int32_t)tile->w) * sd);
    d1y = (int32_t)((int64_t)(tile->y + (int32_t)tile->h) * sd);
    sp_docwin_doc_to_view(dw, (int)d0x, (int)d0y, &x0, &y0);
    sp_docwin_doc_to_view(dw, (int)d1x, (int)d1y, &x1, &y1);
    /* Expand by 2 px for rounding safety during non-integer zoom/scale. */
    if (dw->zoom_pct != 100 || sd != 1) {
        x0 -= 2; y0 -= 2; x1 += 2; y1 += 2;
    }
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > dw->canvas_w) x1 = dw->canvas_w;
    if (y1 > dw->canvas_h) y1 = dw->canvas_h;
    if (x1 < x0) x1 = x0;
    if (y1 < y0) y1 = y0;
    out_rect->x0 = x0;
    out_rect->y0 = y0;
    out_rect->x1 = x1;
    out_rect->y1 = y1;
}

void sp_docwin_format_status(const SpDocWindow *dw, const SpAppState *st,
                             const char *phase_label, char *out, size_t cap)
{
    char wbuf[24], hbuf[24], tbuf[24];
    if (!out || cap == 0) return;
    if (!st || !st->doc_loaded) {
        snprintf(out, cap, "%s", phase_label ? phase_label : "No document");
        return;
    }
    sp_fmt_u64(wbuf, (uint64_t)st->doc_w);
    sp_fmt_u64(hbuf, (uint64_t)st->doc_h);
    if (dw && dw->telem.last_latency_ticks > 0) {
        sp_fmt_u64(tbuf, (uint64_t)dw->telem.last_latency_ticks);
        snprintf(out, cap, "%d%%  %sx%s  %st  %s",
                 st->zoom_pct, wbuf, hbuf, tbuf,
                 phase_label ? phase_label : "");
    } else {
        snprintf(out, cap, "%d%%  %sx%s  %s",
                 st->zoom_pct, wbuf, hbuf,
                 phase_label ? phase_label : "Ready");
    }
}

/* --- 2-inflight tile pipelining ring (Speedup #1) --- */

void sp_tile_ring_reset(SpTileInflightRing *ring)
{
    if (!ring) return;
    memset(ring, 0, sizeof(*ring));
}

int sp_tile_ring_has_room(const SpTileInflightRing *ring)
{
    return (ring && ring->count < SH_TILE_MAX_INFLIGHT) ? 1 : 0;
}

int sp_tile_ring_push(SpTileInflightRing *ring, uint32_t req_id,
                      uint32_t viewport_gen, uint32_t now_ticks,
                      const SpTileReq *req)
{
    uint32_t i;
    if (!ring || !req || ring->count >= SH_TILE_MAX_INFLIGHT) return 0;
    for (i = 0; i < SH_TILE_MAX_INFLIGHT; ++i) {
        if (!ring->slots[i].active) {
            ring->slots[i].active = 1;
            ring->slots[i].req_id = req_id;
            ring->slots[i].viewport_gen = viewport_gen;
            ring->slots[i].submit_ticks = now_ticks;
            ring->slots[i].submit_seq = ++ring->next_submit_seq;
            ring->slots[i].req = *req;
            ring->count++;
            return 1;
        }
    }
    return 0;
}

int sp_tile_ring_pop_match(SpTileInflightRing *ring, uint32_t req_id,
                           uint32_t viewport_gen, SpTileReq *out_req,
                           uint32_t *out_submit_ticks)
{
    uint32_t i;
    if (!ring || ring->count == 0) return 0;
    for (i = 0; i < SH_TILE_MAX_INFLIGHT; ++i) {
        if (ring->slots[i].active &&
            ring->slots[i].req_id == req_id &&
            ring->slots[i].viewport_gen == viewport_gen) {
            if (out_req) *out_req = ring->slots[i].req;
            if (out_submit_ticks) *out_submit_ticks = ring->slots[i].submit_ticks;
            ring->slots[i].active = 0;
            ring->count--;
            return 1;
        }
    }
    return 0;
}

int sp_tile_ring_peek_oldest(const SpTileInflightRing *ring, uint32_t viewport_gen,
                             SpTileReq *out_req, uint32_t *out_submit_ticks)
{
    uint32_t i;
    int best = -1;
    uint32_t best_seq = 0;
    if (!ring || ring->count == 0) return 0;
    for (i = 0; i < SH_TILE_MAX_INFLIGHT; ++i) {
        if (ring->slots[i].active &&
            (viewport_gen == 0u || ring->slots[i].viewport_gen == viewport_gen)) {
            /* Break same-tick ties strictly by monotonic submit_seq, never slot index. */
            if (best < 0 || (int32_t)(ring->slots[i].submit_seq - best_seq) < 0) {
                best = (int)i;
                best_seq = ring->slots[i].submit_seq;
            }
        }
    }
    if (best < 0) return 0;
    if (out_req) *out_req = ring->slots[best].req;
    if (out_submit_ticks) *out_submit_ticks = ring->slots[best].submit_ticks;
    return 1;
}

int sp_tile_ring_pop_oldest(SpTileInflightRing *ring, SpTileReq *out_req,
                            uint32_t *out_submit_ticks)
{
    uint32_t i;
    int best = -1;
    uint32_t best_seq = 0;
    if (!ring || ring->count == 0) return 0;
    for (i = 0; i < SH_TILE_MAX_INFLIGHT; ++i) {
        if (ring->slots[i].active) {
            /* Break same-tick ties strictly by monotonic submit_seq, never slot index. */
            if (best < 0 || (int32_t)(ring->slots[i].submit_seq - best_seq) < 0) {
                best = (int)i;
                best_seq = ring->slots[i].submit_seq;
            }
        }
    }
    if (best < 0) return 0;
    if (out_req) *out_req = ring->slots[best].req;
    if (out_submit_ticks) *out_submit_ticks = ring->slots[best].submit_ticks;
    ring->slots[best].active = 0;
    ring->count--;
    return 1;
}

int sp_tile_ring_oldest_wait(const SpTileInflightRing *ring, uint32_t now_ticks,
                             uint32_t *out_ticks)
{
    uint32_t i;
    int found = 0;
    uint32_t max_wait = 0;
    if (!ring || ring->count == 0) return 0;
    for (i = 0; i < SH_TILE_MAX_INFLIGHT; ++i) {
        if (ring->slots[i].active) {
            uint32_t age = (uint32_t)(now_ticks - ring->slots[i].submit_ticks);
            if (!found || age > max_wait) {
                max_wait = age;
                found = 1;
            }
        }
    }
    if (out_ticks) *out_ticks = max_wait;
    return found;
}

void sp_telem_begin_batch(SpTelemetry *t, uint32_t now_ticks)
{
    if (!t) return;
    t->submit_ticks = now_ticks;
    t->first_tile_ticks = 0;
    t->final_tile_ticks = 0;
    t->last_tile_count = 0;
}

void sp_telem_note_tile(SpTelemetry *t, uint32_t now_ticks, int is_final_tile)
{
    if (!t) return;
    if (t->last_tile_count == 0) {
        t->first_tile_ticks = now_ticks;
    }
    t->last_tile_count++;
    if (is_final_tile) {
        t->final_tile_ticks = now_ticks;
        t->last_latency_ticks = (uint32_t)(now_ticks - t->submit_ticks);
        t->total_batches++;
        t->total_latency_ticks += t->last_latency_ticks;
    }
}

void sp_docwin_reset_tiles(SpDocWindow *dw)
{
    if (!dw) return;
    dw->tile_q_head = 0;
    dw->tile_q_tail = 0;
    sp_tile_ring_reset(&dw->inflight);
}

void sp_docwin_enqueue_tile(SpDocWindow *dw, int32_t x, int32_t y, uint16_t w, uint16_t h)
{
    int next_tail;
    if (!dw || w == 0 || h == 0 || w > SH_TILE_SIZE || h > SH_TILE_SIZE) return;
    next_tail = (dw->tile_q_tail + 1) % (int)SP_TILE_QUEUE_MAX;
    if (next_tail == dw->tile_q_head) return;
    dw->tile_q[dw->tile_q_tail].x = x;
    dw->tile_q[dw->tile_q_tail].y = y;
    dw->tile_q[dw->tile_q_tail].w = w;
    dw->tile_q[dw->tile_q_tail].h = h;
    dw->tile_q_tail = next_tail;
}

int sp_docwin_dequeue_tile(SpDocWindow *dw, SpTileReq *out_req)
{
    if (!dw || dw->tile_q_head == dw->tile_q_tail) return 0;
    if (out_req) *out_req = dw->tile_q[dw->tile_q_head];
    dw->tile_q_head = (dw->tile_q_head + 1) % (int)SP_TILE_QUEUE_MAX;
    return 1;
}

void sp_docwin_queue_visible_tiles(SpDocWindow *dw, uint32_t doc_w, uint32_t doc_h,
                                   int32_t d_x0, int32_t d_y0, int32_t d_x1, int32_t d_y1)
{
    int32_t vx0, vy0, vx1, vy1;
    int32_t ix0, iy0, ix1, iy1;
    int32_t sx0, sy0, sx1, sy1, tx, ty;
    int32_t scale_den, max_sw, max_sh;
    if (!dw || doc_w == 0 || doc_h == 0) return;

    sp_docwin_visible_doc_rect(dw, doc_w, doc_h, &vx0, &vy0, &vx1, &vy1);
    ix0 = (d_x0 > vx0) ? d_x0 : vx0;
    iy0 = (d_y0 > vy0) ? d_y0 : vy0;
    ix1 = (d_x1 < vx1) ? d_x1 : vx1;
    iy1 = (d_y1 < vy1) ? d_y1 : vy1;
    if (ix0 >= ix1 || iy0 >= iy1) return;

    scale_den = (dw->scale_den > 0u) ? (int32_t)dw->scale_den : 1;
    max_sw = ((int32_t)doc_w + scale_den - 1) / scale_den;
    max_sh = ((int32_t)doc_h + scale_den - 1) / scale_den;

    /* Anchor viewport-sized GWorld to scrolled viewport origin in scaled engine coords. */
    dw->gw_origin_x = vx0 / scale_den;
    dw->gw_origin_y = vy0 / scale_den;
    dw->gw_scale_den = scale_den;

    sx0 = ix0 / scale_den;
    sy0 = iy0 / scale_den;
    sx1 = (ix1 + scale_den - 1) / scale_den;
    sy1 = (iy1 + scale_den - 1) / scale_den;

    if (sx0 < 0) sx0 = 0;
    if (sy0 < 0) sy0 = 0;
    if (sx1 > max_sw) sx1 = max_sw;
    if (sy1 > max_sh) sy1 = max_sh;
    if (sx0 >= sx1 || sy0 >= sy1) return;

    sx0 = (sx0 / (int32_t)SH_TILE_SIZE) * (int32_t)SH_TILE_SIZE;
    sy0 = (sy0 / (int32_t)SH_TILE_SIZE) * (int32_t)SH_TILE_SIZE;
    for (ty = sy0; ty < sy1; ty += (int32_t)SH_TILE_SIZE) {
        uint16_t th = (uint16_t)((ty + (int32_t)SH_TILE_SIZE > max_sh) ? (max_sh - ty) : (int32_t)SH_TILE_SIZE);
        for (tx = sx0; tx < sx1; tx += (int32_t)SH_TILE_SIZE) {
            uint16_t tw = (uint16_t)((tx + (int32_t)SH_TILE_SIZE > max_sw) ? (max_sw - tx) : (int32_t)SH_TILE_SIZE);
            sp_docwin_enqueue_tile(dw, tx, ty, tw, th);
        }
    }
}

/* --- Pure-C11 Selection, Lasso, Crop & Multi-Doc 6 MiB GWorld Budget --- */

void sp_clamp_doc_point(int dx, int dy, uint32_t doc_w, uint32_t doc_h,
                        int *out_x, int *out_y)
{
    int max_x = (int)doc_w;
    int max_y = (int)doc_h;
    if (max_x < 0) max_x = 0;
    if (max_y < 0) max_y = 0;
    if (dx < 0) dx = 0;
    if (dx > max_x) dx = max_x;
    if (dy < 0) dy = 0;
    if (dy > max_y) dy = max_y;
    if (out_x) *out_x = dx;
    if (out_y) *out_y = dy;
}

int sp_normalize_doc_rect(int x0, int y0, int x1, int y1,
                          uint32_t doc_w, uint32_t doc_h,
                          int *out_x, int *out_y, int *out_w, int *out_h)
{
    int lo_x = (x0 < x1) ? x0 : x1;
    int hi_x = (x0 < x1) ? x1 : x0;
    int lo_y = (y0 < y1) ? y0 : y1;
    int hi_y = (y0 < y1) ? y1 : y0;
    if (doc_w == 0 || doc_h == 0) return 0;
    if (lo_x < 0) lo_x = 0;
    if (lo_y < 0) lo_y = 0;
    if (hi_x > (int)doc_w) hi_x = (int)doc_w;
    if (hi_y > (int)doc_h) hi_y = (int)doc_h;
    if (lo_x >= (int)doc_w) lo_x = (int)doc_w - 1;
    if (lo_y >= (int)doc_h) lo_y = (int)doc_h - 1;
    if (hi_x <= lo_x) hi_x = lo_x + 1;
    if (hi_y <= lo_y) hi_y = lo_y + 1;
    if (hi_x > (int)doc_w) hi_x = (int)doc_w;
    if (hi_y > (int)doc_h) hi_y = (int)doc_h;
    if (out_x) *out_x = lo_x;
    if (out_y) *out_y = lo_y;
    if (out_w) *out_w = hi_x - lo_x;
    if (out_h) *out_h = hi_y - lo_y;
    return 1;
}

size_t sp_lasso_simplify(const int (*in_pts)[2], size_t in_count,
                         uint32_t doc_w, uint32_t doc_h,
                         int (*out_pts)[2], size_t max_out)
{
    size_t i, kept = 0;
    if (!in_pts || !out_pts || in_count == 0 || max_out == 0) return 0;
    if (max_out > SP_MAX_LASSO_POINTS) max_out = SP_MAX_LASSO_POINTS;

    if (in_count <= max_out) {
        for (i = 0; i < in_count; ++i) {
            int cx, cy;
            sp_clamp_doc_point(in_pts[i][0], in_pts[i][1], doc_w, doc_h, &cx, &cy);
            /* Skip consecutive identical clamped points (except very last if needed). */
            if (kept > 0 && cx == out_pts[kept - 1][0] && cy == out_pts[kept - 1][1]) {
                continue;
            }
            out_pts[kept][0] = cx;
            out_pts[kept][1] = cy;
            kept++;
        }
        return kept;
    }

    /* Evenly resample preserving exact start and end endpoints within max_out. */
    for (i = 0; i < max_out; ++i) {
        size_t src_idx = (max_out == 1u)
            ? 0u
            : (size_t)(((uint64_t)i * (uint64_t)(in_count - 1u)) / (uint64_t)(max_out - 1u));
        int cx, cy;
        sp_clamp_doc_point(in_pts[src_idx][0], in_pts[src_idx][1], doc_w, doc_h, &cx, &cy);
        if (kept > 0 && cx == out_pts[kept - 1][0] && cy == out_pts[kept - 1][1]) {
            continue;
        }
        out_pts[kept][0] = cx;
        out_pts[kept][1] = cy;
        kept++;
    }
    return kept;
}

int sp_wire_fmt_select_lasso(char *out, size_t cap,
                             const int (*pts)[2], size_t count,
                             int anti_alias)
{
    size_t i;
    int pos;
    if (!out || cap < 32u || !pts || count < 3u || count > SP_MAX_LASSO_POINTS) {
        return -1;
    }
    pos = snprintf(out, cap, "{\"cmd\":\"select.lasso\",\"params\":{\"anti_alias\":%s,\"points\":[",
                   anti_alias ? "true" : "false");
    if (pos <= 0 || (size_t)pos >= cap) return -1;
    for (i = 0; i < count; ++i) {
        char xb[24], yb[24];
        int n;
        int x = pts[i][0] < 0 ? 0 : pts[i][0];
        int y = pts[i][1] < 0 ? 0 : pts[i][1];
        sp_fmt_u64(xb, (uint64_t)x);
        sp_fmt_u64(yb, (uint64_t)y);
        n = snprintf(out + pos, cap - (size_t)pos, "%s[%s,%s]",
                     (i > 0u) ? "," : "", xb, yb);
        if (n <= 0 || (size_t)n >= cap - (size_t)pos) return -1;
        pos += n;
    }
    if ((size_t)pos + 4u > cap) return -1;
    memcpy(out + pos, "]}}", 4);
    return pos + 3;
}

static int near_pt(int ax, int ay, int bx, int by, int tol)
{
    int dx = ax - bx;
    int dy = ay - by;
    return (dx >= -tol && dx <= tol && dy >= -tol && dy <= tol);
}

SpCropHandle sp_crop_hit_handle(const SpCropState *crop, const SpDocWindow *dw,
                                int vx, int vy)
{
    int x0, y0, x1, y1, mx, my;
    const int tol = 6;
    if (!crop || !crop->active || !dw) return SP_CROP_NONE;
    sp_docwin_doc_to_view(dw, crop->x0, crop->y0, &x0, &y0);
    sp_docwin_doc_to_view(dw, crop->x1, crop->y1, &x1, &y1);
    mx = (x0 + x1) / 2;
    my = (y0 + y1) / 2;

    if (near_pt(vx, vy, x0, y0, tol)) return SP_CROP_NW;
    if (near_pt(vx, vy, x1, y0, tol)) return SP_CROP_NE;
    if (near_pt(vx, vy, x1, y1, tol)) return SP_CROP_SE;
    if (near_pt(vx, vy, x0, y1, tol)) return SP_CROP_SW;
    if (near_pt(vx, vy, mx, y0, tol)) return SP_CROP_N;
    if (near_pt(vx, vy, x1, my, tol)) return SP_CROP_E;
    if (near_pt(vx, vy, mx, y1, tol)) return SP_CROP_S;
    if (near_pt(vx, vy, x0, my, tol)) return SP_CROP_W;
    if (vx >= x0 && vx <= x1 && vy >= y0 && vy <= y1) return SP_CROP_MOVE;
    return SP_CROP_NONE;
}

void sp_crop_drag(SpCropState *crop, SpCropHandle handle,
                  int dx, int dy, uint32_t doc_w, uint32_t doc_h)
{
    int max_x = (int)doc_w;
    int max_y = (int)doc_h;
    if (!crop || !crop->active || max_x < 1 || max_y < 1) return;

    switch (handle) {
    case SP_CROP_MOVE: {
        int w = crop->x1 - crop->x0;
        int h = crop->y1 - crop->y0;
        int nx0 = crop->x0 + dx;
        int ny0 = crop->y0 + dy;
        if (w < 1) w = 1;
        if (h < 1) h = 1;
        if (nx0 < 0) nx0 = 0;
        if (ny0 < 0) ny0 = 0;
        if (nx0 + w > max_x) nx0 = max_x - w;
        if (ny0 + h > max_y) ny0 = max_y - h;
        crop->x0 = nx0;
        crop->y0 = ny0;
        crop->x1 = nx0 + w;
        crop->y1 = ny0 + h;
        break;
    }
    case SP_CROP_NW: crop->x0 += dx; crop->y0 += dy; break;
    case SP_CROP_N:  crop->y0 += dy; break;
    case SP_CROP_NE: crop->x1 += dx; crop->y0 += dy; break;
    case SP_CROP_E:  crop->x1 += dx; break;
    case SP_CROP_SE: crop->x1 += dx; crop->y1 += dy; break;
    case SP_CROP_S:  crop->y1 += dy; break;
    case SP_CROP_SW: crop->x0 += dx; crop->y1 += dy; break;
    case SP_CROP_W:  crop->x0 += dx; break;
    default: return;
    }

    if (handle != SP_CROP_MOVE) {
        if (crop->x0 < 0) crop->x0 = 0;
        if (crop->y0 < 0) crop->y0 = 0;
        if (crop->x1 > max_x) crop->x1 = max_x;
        if (crop->y1 > max_y) crop->y1 = max_y;
        if (crop->x0 > max_x - 1) crop->x0 = max_x - 1;
        if (crop->y0 > max_y - 1) crop->y0 = max_y - 1;
        if (crop->x1 <= crop->x0) {
            if (handle == SP_CROP_W || handle == SP_CROP_NW || handle == SP_CROP_SW) {
                crop->x0 = (crop->x1 > 0) ? (crop->x1 - 1) : 0;
                if (crop->x1 <= crop->x0) crop->x1 = crop->x0 + 1;
            } else {
                crop->x1 = crop->x0 + 1;
            }
        }
        if (crop->y1 <= crop->y0) {
            if (handle == SP_CROP_N || handle == SP_CROP_NW || handle == SP_CROP_NE) {
                crop->y0 = (crop->y1 > 0) ? (crop->y1 - 1) : 0;
                if (crop->y1 <= crop->y0) crop->y1 = crop->y0 + 1;
            } else {
                crop->y1 = crop->y0 + 1;
            }
        }
    }
}

int sp_crop_fmt_exec(const SpCropState *crop, char *out, size_t cap)
{
    char b0[24], b1[24], b2[24], b3[24];
    int n, w, h;
    if (!crop || !crop->active || !out || cap < 48u) return -1;
    w = crop->x1 - crop->x0;
    h = crop->y1 - crop->y0;
    if (w < 1 || h < 1 || crop->x0 < 0 || crop->y0 < 0) return -1;
    sp_fmt_u64(b0, (uint64_t)crop->x0);
    sp_fmt_u64(b1, (uint64_t)crop->y0);
    sp_fmt_u64(b2, (uint64_t)w);
    sp_fmt_u64(b3, (uint64_t)h);
    n = snprintf(out, cap,
                 "{\"cmd\":\"document.crop\",\"params\":{\"x\":%s,\"y\":%s,\"w\":%s,\"h\":%s}}",
                 b0, b1, b2, b3);
    return (n > 0 && (size_t)n < cap) ? n : -1;
}

int sp_docwin_plan_gworld_evict(const SpDocWindow *docs, uint32_t max_docs,
                                uint32_t active_idx, uint32_t need_bytes,
                                uint32_t budget_bytes)
{
    uint32_t i;
    uint64_t total = 0;
    int best = -1;
    uint32_t best_seq = 0;
    if (!docs || max_docs == 0) return -1;
    for (i = 0; i < max_docs; ++i) {
        if (docs[i].active) total += (uint64_t)docs[i].gw_bytes;
    }
    if (total + (uint64_t)need_bytes <= (uint64_t)budget_bytes) return -1;
    for (i = 0; i < max_docs; ++i) {
        if (i == active_idx || !docs[i].active || docs[i].gw_bytes == 0) continue;
        if (best < 0 || docs[i].last_active_seq < best_seq) {
            best = (int)i;
            best_seq = docs[i].last_active_seq;
        }
    }
    return best;
}

int sp_docwin_blit_bounds(const SpDocWindow *dw, int gw_w, int gw_h,
                          uint32_t doc_w, uint32_t doc_h,
                          int32_t *out_src_w, int32_t *out_src_h,
                          int *out_vx0, int *out_vy0,
                          int *out_vx1, int *out_vy1)
{
    int32_t sd, doc_sw, doc_sh, src_w, src_h, g_src_w, g_src_h;
    int zoom, x0, y0, x1, y1;
    if (!dw || gw_w <= 0 || gw_h <= 0 || doc_w == 0u || doc_h == 0u) return 0;
    sd = (dw->gw_scale_den > 0) ? dw->gw_scale_den : 1;
    zoom = (dw->zoom_pct > 0) ? dw->zoom_pct : 100;
    src_w = (int32_t)(((int64_t)dw->canvas_w * 100 + zoom - 1) / zoom);
    src_h = (int32_t)(((int64_t)dw->canvas_h * 100 + zoom - 1) / zoom);
    g_src_w = (src_w + sd - 1) / sd;
    g_src_h = (src_h + sd - 1) / sd;
    if (g_src_w > gw_w) g_src_w = gw_w;
    if (g_src_h > gw_h) g_src_h = gw_h;

    /* Clamp GWorld blit source strictly to the current document's scaled bounds so
       shrinking via Crop/Canvas Size never exposes stale pre-crop pixels. */
    doc_sw = (int32_t)(((int64_t)doc_w + sd - 1) / sd) - dw->gw_origin_x;
    doc_sh = (int32_t)(((int64_t)doc_h + sd - 1) / sd) - dw->gw_origin_y;
    if (doc_sw < 0) doc_sw = 0;
    if (doc_sh < 0) doc_sh = 0;
    if (g_src_w > doc_sw) g_src_w = doc_sw;
    if (g_src_h > doc_sh) g_src_h = doc_sh;
    if (g_src_w <= 0 || g_src_h <= 0) return 0;

    {
        int64_t ox_doc = (int64_t)dw->gw_origin_x * (int64_t)sd;
        int64_t oy_doc = (int64_t)dw->gw_origin_y * (int64_t)sd;
        int64_t doc_ex = ((int64_t)dw->gw_origin_x + (int64_t)g_src_w) * (int64_t)sd;
        int64_t doc_ey = ((int64_t)dw->gw_origin_y + (int64_t)g_src_h) * (int64_t)sd;
        if (ox_doc < -32768) ox_doc = -32768;
        if (ox_doc > 32767) ox_doc = 32767;
        if (oy_doc < -32768) oy_doc = -32768;
        if (oy_doc > 32767) oy_doc = 32767;
        if (doc_ex > (int64_t)doc_w) doc_ex = (int64_t)doc_w;
        if (doc_ey > (int64_t)doc_h) doc_ey = (int64_t)doc_h;
        sp_docwin_doc_to_view(dw, (int)ox_doc, (int)oy_doc, &x0, &y0);
        sp_docwin_doc_to_view(dw, (int)doc_ex, (int)doc_ey, &x1, &y1);
        if (x0 < -32768) x0 = -32768;
        if (x0 > 32767) x0 = 32767;
        if (y0 < -32768) y0 = -32768;
        if (y0 > 32767) y0 = 32767;
        if (x1 < -32768) x1 = -32768;
        if (x1 > 32767) x1 = 32767;
        if (y1 < -32768) y1 = -32768;
        if (y1 > 32767) y1 = 32767;
    }
    if (x1 <= x0 || y1 <= y0) return 0;
    if (out_src_w) *out_src_w = g_src_w;
    if (out_src_h) *out_src_h = g_src_h;
    if (out_vx0) *out_vx0 = x0;
    if (out_vy0) *out_vy0 = y0;
    if (out_vx1) *out_vx1 = x1;
    if (out_vy1) *out_vy1 = y1;
    return 1;
}

int sp_docwin_sync_selection_from_inspect(SpDocWindow *dw, int has_selection)
{
    int had;
    if (!dw || has_selection) return 0;
    had = (dw->sel_outline.has_selection || dw->sel_outline.seg_count > 0u) ? 1 : 0;
    memset(&dw->sel_outline, 0, sizeof(dw->sel_outline));
    dw->sel_phase = 0;
    return had;
}

/* --- Pure-C11 live-paint point queue & preview gating --- */

void sp_live_q_init(SpLivePaintQueue *q, float x, float y)
{
    if (!q) return;
    memset(q, 0, sizeof(*q));
    q->pts[0][0] = x;
    q->pts[0][1] = y;
    q->pts[0][2] = 1.0f;
    q->count = 1u;
}

void sp_live_q_push(SpLivePaintQueue *q, float x, float y)
{
    if (!q) return;
    if (q->count == 0u) {
        sp_live_q_init(q, x, y);
        return;
    }
    if (q->pts[q->count - 1u][0] == x && q->pts[q->count - 1u][1] == y) {
        return;
    }
    if (q->count >= SP_LIVE_Q_CAP) {
        /* Decimate interior odd points in-place, preserving pts[0] and the prior tail. */
        size_t dst = 1u, src = 2u;
        size_t last = q->count - 1u;
        while (src < last) {
            q->pts[dst][0] = q->pts[src][0];
            q->pts[dst][1] = q->pts[src][1];
            q->pts[dst][2] = q->pts[src][2];
            dst++;
            src += 2u;
        }
        q->pts[dst][0] = q->pts[last][0];
        q->pts[dst][1] = q->pts[last][1];
        q->pts[dst][2] = q->pts[last][2];
        q->count = dst + 1u;
    }
    q->pts[q->count][0] = x;
    q->pts[q->count][1] = y;
    q->pts[q->count][2] = 1.0f;
    q->count++;
}

size_t sp_live_q_take_chunk(SpLivePaintQueue *q, float (*out_pts)[3],
                            size_t max_pts, size_t *out_n)
{
    size_t n, i;
    if (out_n) *out_n = 0u;
    if (!q || !out_pts || max_pts < 2u || q->count < 2u) {
        return 0u;
    }
    n = (q->count < max_pts) ? q->count : max_pts;
    for (i = 0u; i < n; ++i) {
        out_pts[i][0] = q->pts[i][0];
        out_pts[i][1] = q->pts[i][1];
        out_pts[i][2] = q->pts[i][2];
    }
    /* Keep the last flushed point at index 0 so the next chunk joins seamlessly. */
    {
        size_t remain = q->count - (n - 1u);
        for (i = 0u; i < remain; ++i) {
            q->pts[i][0] = q->pts[n - 1u + i][0];
            q->pts[i][1] = q->pts[n - 1u + i][1];
            q->pts[i][2] = q->pts[n - 1u + i][2];
        }
        q->count = remain;
    }
    if (out_n) *out_n = n;
    return n;
}

int sp_live_paint_allow_qd_preview(int is_eraser, int opacity, int flow)
{
    if (is_eraser) return 0;
    return (opacity >= 85 && flow >= 85) ? 1 : 0;
}

int sp_docwin_preview_view_diameter(int brush_size, int zoom_pct)
{
    int64_t z, sz, vsz;
    z = (zoom_pct <= 0) ? 100 : (zoom_pct > 3200 ? 3200 : (int64_t)zoom_pct);
    sz = (brush_size < 1) ? 1 : (brush_size > 5000 ? 5000 : (int64_t)brush_size);
    vsz = (sz * z + 50) / 100;
    if (vsz < 1) vsz = 1;
    if (vsz > 512) vsz = 512;
    return (int)vsz;
}

/* --- Classic Mac OS 9 document window implementation --- */

#if !defined(SP_HOST_TEST)

static void docwin_layout_bars(SpDocWindow *dw)
{
    Rect hr, vr;
    int bar = SP_DOCWIN_BAR_PX;
    int status_w = SP_DOCWIN_STATUS_W;
    int r_off;
    int inner_w, inner_h;
    if (!dw || !dw->window) return;
    r_off = (dw->ruler_offset > 0) ? SP_RULER_PX : 0;
    if (status_w > dw->win_w - bar - 64) {
        status_w = (dw->win_w > bar + 64) ? (dw->win_w - bar - 64) : 0;
    }
    inner_w = (dw->win_w > bar) ? (dw->win_w - bar) : dw->win_w;
    inner_h = (dw->win_h > bar) ? (dw->win_h - bar) : dw->win_h;
    dw->canvas_w = (inner_w > r_off) ? (inner_w - r_off) : inner_w;
    dw->canvas_h = (inner_h > r_off) ? (inner_h - r_off) : inner_h;

    SetRect(&vr, inner_w, -1, dw->win_w + 1, inner_h + 1);
    SetRect(&hr, status_w, inner_h, inner_w + 1, dw->win_h + 1);
    if (dw->vscroll) {
        MoveControl(dw->vscroll, vr.left, vr.top);
        SizeControl(dw->vscroll, (short)(vr.right - vr.left), (short)(vr.bottom - vr.top));
    }
    if (dw->hscroll) {
        MoveControl(dw->hscroll, hr.left, hr.top);
        SizeControl(dw->hscroll, (short)(hr.right - hr.left), (short)(hr.bottom - hr.top));
    }
}

void sp_docwin_set_rulers_mac(SpDocWindow *dw, const SpAppState *st, int visible)
{
    int want = visible ? SP_RULER_PX : 0;
    Rect r;
    GrafPtr saved;
    if (!dw) return;
    if (dw->ruler_offset == want) return;
    dw->ruler_offset = want;
    docwin_layout_bars(dw);
    sp_docwin_ensure_gworld_mac(dw);
    if (st) sp_docwin_sync_scrollbars_mac(dw, st);
    if (dw->window) {
        GetPort(&saved);
        SetPort(dw->window);
        SetRect(&r, 0, 0, (short)dw->win_w, (short)dw->win_h);
        InvalRect(&r);
        SetPort(saved);
    }
}

void sp_docwin_inval_rulers_mac(SpDocWindow *dw)
{
    Rect r;
    GrafPtr saved;
    if (!dw || !dw->window || dw->ruler_offset <= 0) return;
    GetPort(&saved);
    SetPort(dw->window);
    SetRect(&r, 0, 0, (short)(dw->ruler_offset + dw->canvas_w), (short)dw->ruler_offset);
    InvalRect(&r);
    SetRect(&r, 0, 0, (short)dw->ruler_offset, (short)(dw->ruler_offset + dw->canvas_h));
    InvalRect(&r);
    SetPort(saved);
}

int sp_docwin_create_mac_stagger(SpDocWindow *dw, const char *title,
                                  const SpLayout *layout, int stagger_px)
{
    Rect r, vr, hr;
    Str255 ptitle;
    char mtitle[SP_DOC_NAME_MAX];
    int dx, dy;
    if (!dw || !layout) return 0;
    memset(dw, 0, sizeof(*dw));
    dw->win_w = layout->doc_w;
    dw->win_h = layout->doc_h;
    dw->ruler_offset = SP_RULER_PX;
    dw->zoom_pct = 100;
    dw->scale_num = 1;
    dw->scale_den = 1;
    dw->viewport_gen = 1;
    sp_utf8_to_macroman(title ? title : "SheepPhoto", mtitle, sizeof(mtitle));
    snprintf(dw->doc_title, sizeof(dw->doc_title), "%s", mtitle);

    dx = layout->doc_x + stagger_px;
    dy = layout->doc_y + stagger_px;
    SetRect(&r, (short)dx, (short)dy,
            (short)(dx + layout->doc_w), (short)(dy + layout->doc_h));
    LabPString(ptitle, mtitle);
    /* Use Window Manager 2.0 kDocumentWindowClass (6) with close|fullZoom|resizable
     * (0x17; omit collapse box since inCollapseBox is not handled) so document windows
     * participate cleanly in InitFloatingWindows() layering.
     * Fall back to legacy zoomDocProc (8) only if CreateNewWindow fails. */
    {
        enum { kSpDocWindowClass = 6u, kSpDocWindowAttrs = 0x17u };
        if (CreateNewWindow(kSpDocWindowClass, kSpDocWindowAttrs, &r, &dw->window) == 0 &&
            dw->window) {
            SetWTitle(dw->window, ptitle);
        } else {
            dw->window = NewCWindow(NULL, &r, ptitle, false, 8,
                                    (WindowPtr)-1L, true, 0);
        }
    }
    if (!dw->window) return 0;
    (void)SetThemeWindowBackground(dw->window, kThemeBrushDialogBackgroundActive, true);
    SetPort(dw->window);

    SetRect(&vr, dw->win_w - SP_DOCWIN_BAR_PX, -1, dw->win_w + 1, dw->win_h - SP_DOCWIN_BAR_PX + 1);
    SetRect(&hr, SP_DOCWIN_STATUS_W, dw->win_h - SP_DOCWIN_BAR_PX,
            dw->win_w - SP_DOCWIN_BAR_PX + 1, dw->win_h + 1);
    dw->vscroll = NewControl(dw->window, &vr, (ConstStr255Param)"\000", true,
                             0, 0, 0, scrollBarProc, 1);
    dw->hscroll = NewControl(dw->window, &hr, (ConstStr255Param)"\000", true,
                             0, 0, 0, scrollBarProc, 2);
    docwin_layout_bars(dw);
    dw->active = 1;
    return 1;
}

void sp_docwin_set_active_chrome_mac(SpDocWindow *dw, int active)
{
    short hstate = active ? 0 : 255;
    GrafPtr saved;
    if (!dw || !dw->window) return;
    GetPort(&saved);
    SetPort(dw->window);
    HiliteWindow(dw->window, active ? true : false);
    if (dw->vscroll) HiliteControl(dw->vscroll, hstate);
    if (dw->hscroll) HiliteControl(dw->hscroll, hstate);
    SetPort(saved);
}

int sp_docwin_create_mac(SpDocWindow *dw, const char *title, const SpLayout *layout)
{
    return sp_docwin_create_mac_stagger(dw, title, layout, 0);
}

void sp_docwin_set_title_mac(SpDocWindow *dw, const char *title)
{
    char mtitle[SP_DOC_NAME_MAX];
    Str255 ptitle;
    if (!dw || !title) return;
    sp_utf8_to_macroman(title, mtitle, sizeof(mtitle));
    snprintf(dw->doc_title, sizeof(dw->doc_title), "%s", mtitle);
    if (dw->window) {
        LabPString(ptitle, mtitle);
        SetWTitle(dw->window, ptitle);
    }
}

void sp_docwin_evict_gworld_mac(SpDocWindow *dw)
{
    if (!dw) return;
    if (dw->gworld) {
        DisposeGWorld(dw->gworld);
        dw->gworld = NULL;
    }
    SheepHybridCanvasDispose(&dw->surface_canvas);
    dw->surface_gen = 0u;
    dw->surface_w = 0;
    dw->surface_h = 0;
    dw->surface_dirty = 1;
    dw->surface_fail_w = 0;
    dw->surface_fail_h = 0;
    dw->use_surface = 0;
    dw->gw_w = 0;
    dw->gw_h = 0;
    dw->gw_bytes = 0;
    dw->gw_has_pixels = 0;
    dw->gw_evicted = 1;
}

static uint32_t s_extra_gworld_bytes = 0u;
static uint32_t s_cur_overlay_handle = 0u;
static const ShuiOverlay *s_cur_overlay = NULL;
static const ShuiGestureState *s_cur_gesture = NULL;
static uint32_t s_cur_bezier_handle = 0u;
static const ShuiBezierPath *s_cur_bezier = NULL;

void sp_docwin_set_extra_gworld_bytes_mac(uint32_t extra_bytes)
{
    s_extra_gworld_bytes = extra_bytes;
}

void sp_docwin_set_overlay_mac(uint32_t doc_handle, const ShuiOverlay *ovl,
                               const ShuiGestureState *gs)
{
    s_cur_overlay_handle = doc_handle;
    s_cur_overlay = ovl;
    s_cur_gesture = gs;
}

void sp_docwin_set_bezier_mac(uint32_t doc_handle, const ShuiBezierPath *bp)
{
    s_cur_bezier_handle = doc_handle;
    s_cur_bezier = bp;
}

void sp_docwin_ensure_gworld_budget_mac(SpDocWindow *docs, uint32_t max_docs,
                                        uint32_t active_idx)
{
    uint32_t w, h, need, avail_budget;
    int guard = (int)max_docs;
    if (!docs || active_idx >= max_docs) return;
    w = (uint32_t)(docs[active_idx].canvas_w > 0 ? docs[active_idx].canvas_w : 0);
    h = (uint32_t)(docs[active_idx].canvas_h > 0 ? docs[active_idx].canvas_h : 0);
    if (w > 1024u) w = 1024u;
    if (h > 768u) h = 768u;
    need = w * h * 4u;
    if (docs[active_idx].gworld && docs[active_idx].gw_bytes >= need) {
        need = 0u;
    } else if (need > docs[active_idx].gw_bytes) {
        need -= docs[active_idx].gw_bytes;
    }
    avail_budget = (s_extra_gworld_bytes < SP_MAX_TOTAL_GWORLD_BYTES)
                       ? (SP_MAX_TOTAL_GWORLD_BYTES - s_extra_gworld_bytes)
                       : 0u;
    while (guard-- > 0) {
        int ev = sp_docwin_plan_gworld_evict(docs, max_docs, active_idx, need,
                                             avail_budget);
        if (ev < 0) break;
        sp_docwin_evict_gworld_mac(&docs[ev]);
    }
}

void sp_docwin_dispose_mac(SpDocWindow *dw)
{
    if (!dw) return;
    if (dw->engine_handle != 0u && dw->engine_handle == s_cur_overlay_handle) {
        s_cur_overlay_handle = 0u;
        s_cur_overlay = NULL;
        s_cur_gesture = NULL;
    }
    if (dw->engine_handle != 0u && dw->engine_handle == s_cur_bezier_handle) {
        s_cur_bezier_handle = 0u;
        s_cur_bezier = NULL;
    }
    if (dw->gworld) {
        DisposeGWorld(dw->gworld);
        dw->gworld = NULL;
    }
    SheepHybridCanvasDispose(&dw->surface_canvas);
    dw->surface_gen = 0u;
    dw->surface_w = 0;
    dw->surface_h = 0;
    dw->surface_dirty = 0;
    dw->surface_fail_w = 0;
    dw->surface_fail_h = 0;
    dw->use_surface = 0;
    if (dw->window) {
        DisposeWindow(dw->window);
        dw->window = NULL;
    }
    dw->gw_w = 0;
    dw->gw_h = 0;
    dw->gw_bytes = 0;
    dw->hscroll = NULL;
    dw->vscroll = NULL;
    dw->active = 0;
}

void sp_docwin_sync_scrollbars_mac(SpDocWindow *dw, const SpAppState *st)
{
    int zoom, vis_w, vis_h;
    if (!dw || !st) return;
    sp_docwin_update_scroll_bounds(dw, st->doc_w, st->doc_h);
    zoom = (dw->zoom_pct > 0) ? dw->zoom_pct : 100;
    vis_w = (int)(((int64_t)dw->canvas_w * 100) / zoom);
    vis_h = (int)(((int64_t)dw->canvas_h * 100) / zoom);
    if (dw->hscroll) {
        SetControlMaximum(dw->hscroll, (short)(dw->max_scroll_x > 32767 ? 32767 : dw->max_scroll_x));
        SetControlValue(dw->hscroll, (short)(dw->scroll_x > 32767 ? 32767 : dw->scroll_x));
        SetControlViewSize(dw->hscroll, (LONGINT)(vis_w > 0 ? vis_w : 1));
    }
    if (dw->vscroll) {
        SetControlMaximum(dw->vscroll, (short)(dw->max_scroll_y > 32767 ? 32767 : dw->max_scroll_y));
        SetControlValue(dw->vscroll, (short)(dw->scroll_y > 32767 ? 32767 : dw->scroll_y));
        SetControlViewSize(dw->vscroll, (LONGINT)(vis_h > 0 ? vis_h : 1));
    }
}

void sp_docwin_resize_mac(SpDocWindow *dw, const SpAppState *st, int new_w, int new_h)
{
    Rect bounds;
    GrafPtr saved;
    if (!dw || !dw->window) return;
    if (new_w < 260) new_w = 260;
    if (new_h < 180) new_h = 180;
    dw->win_w = new_w;
    dw->win_h = new_h;
    SizeWindow(dw->window, (short)new_w, (short)new_h, true);
    docwin_layout_bars(dw);
    sp_docwin_ensure_gworld_mac(dw);
    if (st) sp_docwin_sync_scrollbars_mac(dw, st);
    GetPort(&saved);
    SetPort(dw->window);
    SetRect(&bounds, 0, 0, new_w, new_h);
    InvalRect(&bounds);
    SetPort(saved);
}

/* Strictly allocates a VIEWPORT-SIZED GWorld ONLY (never doc_w x doc_h). */
void sp_docwin_ensure_gworld_mac(SpDocWindow *dw)
{
    Rect r;
    int w, h;
    if (!dw || dw->use_surface) return;
    w = dw->canvas_w;
    h = dw->canvas_h;
    if (w <= 0 || h <= 0) return;
    if (w > 1024) w = 1024;
    if (h > 768) h = 768;
    if (dw->gworld && dw->gw_w == w && dw->gw_h == h) return;
    if (dw->gworld) {
        DisposeGWorld(dw->gworld);
        dw->gworld = NULL;
        dw->gw_w = 0;
        dw->gw_h = 0;
        dw->gw_bytes = 0;
        dw->gw_has_pixels = 0;
    }
    SetRect(&r, 0, 0, (short)w, (short)h);
    if (NewGWorld(&dw->gworld, 32, &r, NULL, NULL, 0) == noErr && dw->gworld) {
        dw->gw_w = w;
        dw->gw_h = h;
        dw->gw_bytes = (uint32_t)w * (uint32_t)h * 4u;
        dw->gw_has_pixels = 0;
        dw->gw_evicted = 0;
        sp_docwin_clear_checkerboard_mac(dw);
    } else {
        dw->gworld = NULL;
        dw->gw_bytes = 0;
    }
}

void sp_docwin_clear_checkerboard_mac(SpDocWindow *dw)
{
    PixMapHandle pixels;
    uint8_t *base;
    size_t stride;
    int x, y;
    if (!dw || !dw->gworld || dw->gw_w <= 0 || dw->gw_h <= 0) return;
    pixels = GetGWorldPixMap(dw->gworld);
    if (!pixels || !LockPixels(pixels)) return;
    base = (uint8_t *)GetPixBaseAddr(pixels);
    stride = (size_t)((*pixels)->rowBytes & 0x3FFFu);
    if (base && stride >= (size_t)dw->gw_w * 4u) {
        for (y = 0; y < dw->gw_h; ++y) {
            uint8_t *row = base + (size_t)y * stride;
            for (x = 0; x < dw->gw_w; ++x) {
                uint8_t bg = (uint8_t)((((x >> 4) + (y >> 4)) & 1) ? 0xE4u : 0xF2u);
                row[0] = 0xFFu;
                row[1] = bg;
                row[2] = bg;
                row[3] = bg;
                row += 4;
            }
        }
    }
    UnlockPixels(pixels);
}

int sp_docwin_blit_tile_mac(SpDocWindow *dw, const SpTileReq *req, const uint8_t *rgba)
{
    PixMapHandle pixels;
    uint8_t *base, *dst;
    const uint8_t *src;
    size_t stride, src_stride;
    int32_t gx, gy, sx, sy, cw, ch;
    if (!dw || !dw->gworld || !req || !rgba) return 0;
    if (!sp_docwin_tile_gworld_rect(dw, req, dw->gw_w, dw->gw_h,
                                    &gx, &gy, &sx, &sy, &cw, &ch)) {
        return 0;
    }
    pixels = GetGWorldPixMap(dw->gworld);
    if (!pixels || !LockPixels(pixels)) return 0;
    base = (uint8_t *)GetPixBaseAddr(pixels);
    stride = (size_t)((*pixels)->rowBytes & 0x3FFFu);
    if (!base || stride < (size_t)dw->gw_w * 4u) {
        UnlockPixels(pixels);
        return 0;
    }
    src_stride = (size_t)req->w * 4u;
    src = rgba + (size_t)sy * src_stride + (size_t)sx * 4u;
    dst = base + (size_t)gy * stride + (size_t)gx * 4u;
    /* Handle partial tile clipping cleanly row-by-row when tile overhangs viewport. */
    if (sx == 0 && cw == (int32_t)req->w) {
        sp_rgba8_to_qd_argb(src, dst, (uint32_t)cw, (uint32_t)ch, stride,
                            (uint32_t)(dw->gw_origin_x + gx), (uint32_t)(dw->gw_origin_y + gy));
    } else {
        int32_t row;
        for (row = 0; row < ch; ++row) {
            sp_rgba8_to_qd_argb(src + (size_t)row * src_stride,
                                dst + (size_t)row * stride,
                                (uint32_t)cw, 1u, stride,
                                (uint32_t)(dw->gw_origin_x + gx),
                                (uint32_t)(dw->gw_origin_y + gy + row));
        }
    }
    UnlockPixels(pixels);
    dw->gw_has_pixels = 1;
    return 1;
}

/* Speedup #2: tile-rect-only InvalRect (never invalidates whole workspace/palettes). */
void sp_docwin_inval_tile_mac(SpDocWindow *dw, const SpTileReq *req)
{
    SpRect sr;
    Rect r;
    GrafPtr saved;
    int ro;
    if (!dw || !dw->window || !req) return;
    ro = dw->ruler_offset;
    sp_docwin_tile_screen_rect(dw, req, &sr);
    if (sr.x1 <= sr.x0 || sr.y1 <= sr.y0) return;
    SetRect(&r, (short)(sr.x0 + ro), (short)(sr.y0 + ro),
            (short)(sr.x1 + ro), (short)(sr.y1 + ro));
    GetPort(&saved);
    SetPort(dw->window);
    InvalRect(&r);
    SetPort(saved);
}

void sp_docwin_inval_status_mac(SpDocWindow *dw)
{
    Rect r;
    GrafPtr saved;
    int ro, inner_w, inner_h;
    if (!dw || !dw->window) return;
    ro = dw->ruler_offset;
    inner_w = dw->canvas_w + ro;
    inner_h = dw->canvas_h + ro;
    SetRect(&r, 0, (short)inner_h, (short)inner_w, (short)dw->win_h);
    GetPort(&saved);
    SetPort(dw->window);
    InvalRect(&r);
    SetPort(saved);
}

void sp_docwin_inval_canvas_mac(SpDocWindow *dw)
{
    Rect r;
    GrafPtr saved;
    int ro;
    if (!dw || !dw->window) return;
    ro = dw->ruler_offset;
    SetRect(&r, (short)ro, (short)ro, (short)(ro + dw->canvas_w), (short)(ro + dw->canvas_h));
    GetPort(&saved);
    SetPort(dw->window);
    InvalRect(&r);
    SetPort(saved);
}

static const Pattern kAntsPat[8] = {
    {{0xF0, 0x78, 0x3C, 0x1E, 0x0F, 0x87, 0xC3, 0xE1}},
    {{0x78, 0x3C, 0x1E, 0x0F, 0x87, 0xC3, 0xE1, 0xF0}},
    {{0x3C, 0x1E, 0x0F, 0x87, 0xC3, 0xE1, 0xF0, 0x78}},
    {{0x1E, 0x0F, 0x87, 0xC3, 0xE1, 0xF0, 0x78, 0x3C}},
    {{0x0F, 0x87, 0xC3, 0xE1, 0xF0, 0x78, 0x3C, 0x1E}},
    {{0x87, 0xC3, 0xE1, 0xF0, 0x78, 0x3C, 0x1E, 0x0F}},
    {{0xC3, 0xE1, 0xF0, 0x78, 0x3C, 0x1E, 0x0F, 0x87}},
    {{0xE1, 0xF0, 0x78, 0x3C, 0x1E, 0x0F, 0x87, 0xC3}}
};

static const Pattern kDimPat = {
    {0xAA, 0x55, 0xAA, 0x55, 0xAA, 0x55, 0xAA, 0x55}
};

static void draw_marching_ants(const SpDocWindow *dw)
{
    uint32_t i;
    int ro;
    if (!dw || !dw->sel_outline.has_selection || dw->sel_outline.seg_count == 0) return;
    ro = dw->ruler_offset;
    PenNormal();
    PenPat(&kAntsPat[dw->sel_phase & 7]);
    ForeColor(blackColor);
    BackColor(whiteColor);
    for (i = 0; i < dw->sel_outline.seg_count; ++i) {
        int vx0, vy0, vx1, vy1;
        sp_docwin_doc_to_view(dw, dw->sel_outline.segs[i].x0, dw->sel_outline.segs[i].y0, &vx0, &vy0);
        sp_docwin_doc_to_view(dw, dw->sel_outline.segs[i].x1, dw->sel_outline.segs[i].y1, &vx1, &vy1);
        MoveTo((short)(vx0 + ro), (short)(vy0 + ro));
        LineTo((short)(vx1 + ro), (short)(vy1 + ro));
    }
    PenNormal();
    ForeColor(blackColor);
    BackColor(whiteColor);
}

void sp_docwin_draw_marching_ants_mac(const SpDocWindow *dw)
{
    GrafPtr saved;
    Rect clip_r;
    RgnHandle saved_clip;
    int ro;
    if (!dw || !dw->window || !dw->sel_outline.has_selection || dw->sel_outline.seg_count == 0) {
        return;
    }
    ro = dw->ruler_offset;
    GetPort(&saved);
    SetPort(dw->window);
    saved_clip = NewRgn();
    if (saved_clip) GetClip(saved_clip);
    SetRect(&clip_r, (short)ro, (short)ro, (short)(ro + dw->canvas_w), (short)(ro + dw->canvas_h));
    ClipRect(&clip_r);
    draw_marching_ants(dw);
    if (saved_clip) {
        SetClip(saved_clip);
        DisposeRgn(saved_clip);
    }
    SetPort(saved);
}

static void draw_crop_handle_box(int cx, int cy)
{
    Rect hr;
    SetRect(&hr, (short)(cx - 3), (short)(cy - 3), (short)(cx + 3), (short)(cy + 3));
    ForeColor(whiteColor);
    PaintRect(&hr);
    ForeColor(blackColor);
    FrameRect(&hr);
}

static void draw_crop_overlay(const SpDocWindow *dw, const SpAppState *st)
{
    int x0, y0, x1, y1, mx, my, dw0, dh0, dw1, dh1, ro;
    Rect r, outer;
    if (!dw || !dw->crop.active || !st) return;
    ro = dw->ruler_offset;

    sp_docwin_doc_to_view(dw, 0, 0, &dw0, &dh0);
    sp_docwin_doc_to_view(dw, (int)st->doc_w, (int)st->doc_h, &dw1, &dh1);
    if (dw0 < 0) dw0 = 0;
    if (dh0 < 0) dh0 = 0;
    if (dw1 > dw->canvas_w) dw1 = dw->canvas_w;
    if (dh1 > dw->canvas_h) dh1 = dw->canvas_h;
    dw0 += ro; dh0 += ro; dw1 += ro; dh1 += ro;

    sp_docwin_doc_to_view(dw, dw->crop.x0, dw->crop.y0, &x0, &y0);
    sp_docwin_doc_to_view(dw, dw->crop.x1, dw->crop.y1, &x1, &y1);
    x0 += ro; y0 += ro; x1 += ro; y1 += ro;
    mx = (x0 + x1) / 2;
    my = (y0 + y1) / 2;

    /* Classic 50% stipple dimming outside crop rect (Platinum/Onyx safe). */
    PenNormal();
    PenPat(&kDimPat);
    PenMode(patOr);
    ForeColor(blackColor);
    BackColor(whiteColor);
    if (y0 > dh0) { SetRect(&outer, (short)dw0, (short)dh0, (short)dw1, (short)y0); PaintRect(&outer); }
    if (y1 < dh1) { SetRect(&outer, (short)dw0, (short)y1, (short)dw1, (short)dh1); PaintRect(&outer); }
    if (x0 > dw0) { SetRect(&outer, (short)dw0, (short)y0, (short)x0, (short)y1); PaintRect(&outer); }
    if (x1 < dw1) { SetRect(&outer, (short)x1, (short)y0, (short)dw1, (short)y1); PaintRect(&outer); }

    PenNormal();
    ForeColor(blackColor);
    BackColor(whiteColor);
    SetRect(&r, (short)x0, (short)y0, (short)x1, (short)y1);
    FrameRect(&r);

    /* 8 corner/edge handles. */
    draw_crop_handle_box(x0, y0);
    draw_crop_handle_box(mx, y0);
    draw_crop_handle_box(x1, y0);
    draw_crop_handle_box(x1, my);
    draw_crop_handle_box(x1, y1);
    draw_crop_handle_box(mx, y1);
    draw_crop_handle_box(x0, y1);
    draw_crop_handle_box(x0, my);

    PenNormal();
    ForeColor(blackColor);
    BackColor(whiteColor);
}

static RgnHandle clip_to_canvas_mac(const SpDocWindow *dw)
{
    RgnHandle saved = NewRgn();
    if (saved) {
        Rect clip_r;
        int ro = dw->ruler_offset;
        GetClip(saved);
        SetRect(&clip_r, (short)ro, (short)ro,
                (short)(ro + dw->canvas_w), (short)(ro + dw->canvas_h));
        ClipRect(&clip_r);
    }
    return saved;
}

static void restore_clip_mac(RgnHandle saved)
{
    if (saved) {
        SetClip(saved);
        DisposeRgn(saved);
    }
}

void sp_docwin_xor_rect_mac(const SpDocWindow *dw, int x0, int y0, int x1, int y1)
{
    GrafPtr saved;
    RgnHandle saved_clip;
    Rect r;
    int ro;
    int lx = (x0 < x1) ? x0 : x1;
    int rx = (x0 < x1) ? x1 : x0;
    int ty = (y0 < y1) ? y0 : y1;
    int by = (y0 < y1) ? y1 : y0;
    if (!dw || !dw->window) return;
    ro = dw->ruler_offset;
    GetPort(&saved);
    SetPort(dw->window);
    saved_clip = clip_to_canvas_mac(dw);
    PenNormal();
    PenMode(patXor);
    PenPat(&kAntsPat[0]);
    ForeColor(blackColor);
    BackColor(whiteColor);
    SetRect(&r, (short)(lx + ro), (short)(ty + ro), (short)(rx + ro), (short)(by + ro));
    FrameRect(&r);
    PenNormal();
    restore_clip_mac(saved_clip);
    SetPort(saved);
}

void sp_docwin_xor_oval_mac(const SpDocWindow *dw, int x0, int y0, int x1, int y1)
{
    GrafPtr saved;
    RgnHandle saved_clip;
    Rect r;
    int ro;
    int lx = (x0 < x1) ? x0 : x1;
    int rx = (x0 < x1) ? x1 : x0;
    int ty = (y0 < y1) ? y0 : y1;
    int by = (y0 < y1) ? y1 : y0;
    if (!dw || !dw->window) return;
    ro = dw->ruler_offset;
    GetPort(&saved);
    SetPort(dw->window);
    saved_clip = clip_to_canvas_mac(dw);
    PenNormal();
    PenMode(patXor);
    PenPat(&kAntsPat[0]);
    ForeColor(blackColor);
    BackColor(whiteColor);
    SetRect(&r, (short)(lx + ro), (short)(ty + ro), (short)(rx + ro), (short)(by + ro));
    FrameOval(&r);
    PenNormal();
    restore_clip_mac(saved_clip);
    SetPort(saved);
}

void sp_docwin_xor_line_mac(const SpDocWindow *dw, int x0, int y0, int x1, int y1)
{
    GrafPtr saved;
    RgnHandle saved_clip;
    int ro;
    if (!dw || !dw->window) return;
    ro = dw->ruler_offset;
    GetPort(&saved);
    SetPort(dw->window);
    saved_clip = clip_to_canvas_mac(dw);
    PenNormal();
    PenMode(patXor);
    PenPat(&kAntsPat[0]);
    ForeColor(blackColor);
    BackColor(whiteColor);
    MoveTo((short)(x0 + ro), (short)(y0 + ro));
    LineTo((short)(x1 + ro), (short)(y1 + ro));
    PenNormal();
    restore_clip_mac(saved_clip);
    SetPort(saved);
}

void sp_docwin_xor_poly_mac(const SpDocWindow *dw, const int (*pts)[2], size_t count)
{
    GrafPtr saved;
    RgnHandle saved_clip;
    size_t i;
    int ro;
    if (!dw || !dw->window || !pts || count < 2u) return;
    ro = dw->ruler_offset;
    GetPort(&saved);
    SetPort(dw->window);
    saved_clip = clip_to_canvas_mac(dw);
    PenNormal();
    PenMode(patXor);
    PenPat(&kAntsPat[0]);
    ForeColor(blackColor);
    BackColor(whiteColor);
    MoveTo((short)(pts[0][0] + ro), (short)(pts[0][1] + ro));
    for (i = 1; i < count; ++i) {
        LineTo((short)(pts[i][0] + ro), (short)(pts[i][1] + ro));
    }
    PenNormal();
    restore_clip_mac(saved_clip);
    SetPort(saved);
}

static void draw_rulers(const SpDocWindow *dw, const SpAppState *st)
{
    unsigned long bg = LabSurface();
    unsigned long fg = LabText();
    int ro = dw->ruler_offset;
    int cw = dw->canvas_w;
    int ch = dw->canvas_h;
    int zoom = (dw->zoom_pct > 0) ? dw->zoom_pct : 100;
    int major = 100, minor = 25;
    int d0, d1, d;
    char nbuf[16];

    if (ro <= 0) return;
    sp_docwin_ruler_step(zoom, &major, &minor);

    /* Ruler backgrounds & corner box. */
    boxFill(0, 0, ro + cw, ro, bg);
    boxFill(0, 0, ro, ro + ch, bg);
    boxFill(0, ro - 1, ro + cw, 1, shade);
    boxFill(ro - 1, 0, 1, ro + ch, shade);

    font(9, normal, fg);

    /* Horizontal (top) ruler. */
    d0 = (dw->scroll_x / minor) * minor;
    d1 = dw->scroll_x + (int)(((int64_t)cw * 100) / zoom) + minor;
    for (d = d0; d <= d1; d += minor) {
        int vx, is_maj;
        if (d < 0) continue;
        sp_docwin_doc_to_view(dw, d, 0, &vx, NULL);
        if (vx < 0 || vx >= cw) continue;
        is_maj = (major > 0 && (d % major) == 0);
        color(fg);
        MoveTo((short)(ro + vx), (short)(ro - 1));
        LineTo((short)(ro + vx), (short)(is_maj ? 2 : (ro - 5)));
        if (is_maj) {
            snprintf(nbuf, sizeof(nbuf), "%d", d);
            label(ro + vx + 2, 10, nbuf);
        }
    }

    /* Vertical (left) ruler. */
    d0 = (dw->scroll_y / minor) * minor;
    d1 = dw->scroll_y + (int)(((int64_t)ch * 100) / zoom) + minor;
    for (d = d0; d <= d1; d += minor) {
        int vy, is_maj;
        if (d < 0) continue;
        sp_docwin_doc_to_view(dw, 0, d, NULL, &vy);
        if (vy < 0 || vy >= ch) continue;
        is_maj = (major > 0 && (d % major) == 0);
        color(fg);
        MoveTo((short)(ro - 1), (short)(ro + vy));
        LineTo((short)(is_maj ? 2 : (ro - 5)), (short)(ro + vy));
        if (is_maj) {
            snprintf(nbuf, sizeof(nbuf), "%d", d);
            label(2, ro + vy + 9, nbuf);
        }
    }

    /* Live cursor hairline tick marker. */
    if (st && st->has_cursor) {
        int cvx, cvy;
        sp_docwin_doc_to_view(dw, st->cursor_doc_x, st->cursor_doc_y, &cvx, &cvy);
        color(sea);
        if (cvx >= 0 && cvx < cw) {
            MoveTo((short)(ro + cvx), 1);
            LineTo((short)(ro + cvx), (short)(ro - 1));
        }
        if (cvy >= 0 && cvy < ch) {
            MoveTo(1, (short)(ro + cvy));
            LineTo((short)(ro - 1), (short)(ro + cvy));
        }
    }

    /* Corner square origin marker. */
    boxFill(0, 0, ro - 1, ro - 1, bg);
    boxFill(ro - 1, 0, 1, ro, shade);
    boxFill(0, ro - 1, ro, 1, shade);
    ForeColor(blackColor);
    BackColor(whiteColor);
}

static void draw_canvas_overlays(const SpDocWindow *dw, const SpAppState *st)
{
    int ro, cw, ch;
    if (!dw || !st) return;
    ro = dw->ruler_offset;
    cw = dw->canvas_w;
    ch = dw->canvas_h;
    if (dw->sel_outline.has_selection) {
        draw_marching_ants(dw);
    }
    if (dw->is_engine_doc && dw->engine_handle != 0u &&
        ((dw->engine_handle == s_cur_overlay_handle && (s_cur_overlay || s_cur_gesture)) ||
         (dw->engine_handle == s_cur_bezier_handle && s_cur_bezier && s_cur_bezier->count > 0))) {
        ShuiOverlayView ov;
        double zoom = (dw->zoom_pct > 0) ? (double)dw->zoom_pct : 100.0;
        double scale = zoom / 100.0;
        memset(&ov, 0, sizeof(ov));
        ov.origin_x = (double)ro - (double)dw->scroll_x * scale;
        ov.origin_y = (double)ro - (double)dw->scroll_y * scale;
        ov.scale = scale;
        ov.clip.x = (int16_t)ro;
        ov.clip.y = (int16_t)ro;
        ov.clip.w = (int16_t)cw;
        ov.clip.h = (int16_t)ch;
        ov.doc_w = (double)st->doc_w;
        ov.doc_h = (double)st->doc_h;
        if (dw->engine_handle == s_cur_overlay_handle && (s_cur_overlay || s_cur_gesture)) {
            shui_overlay_draw_mac(s_cur_overlay, &ov, s_cur_gesture);
        }
        if (dw->engine_handle == s_cur_bezier_handle && s_cur_bezier && s_cur_bezier->count > 0) {
            shui_bezier_draw_mac(s_cur_bezier, &ov);
        }
    }
    if (dw->crop.active) {
        draw_crop_overlay(dw, st);
    }
}

int sp_docwin_has_overlays_mac(const SpDocWindow *dw)
{
    if (!dw) return 0;
    if (dw->sel_outline.has_selection || dw->crop.active) return 1;
    if (dw->is_engine_doc && dw->engine_handle != 0u &&
        ((dw->engine_handle == s_cur_overlay_handle && (s_cur_overlay || s_cur_gesture)) ||
         (dw->engine_handle == s_cur_bezier_handle && s_cur_bezier && s_cur_bezier->count > 0))) {
        return 1;
    }
    return 0;
}

void sp_docwin_draw_overlays_mac(const SpDocWindow *dw, const SpAppState *st)
{
    GrafPtr saved;
    RgnHandle saved_clip;
    if (!dw || !dw->window || !st) return;
    GetPort(&saved);
    SetPort(dw->window);
    saved_clip = clip_to_canvas_mac(dw);
    draw_canvas_overlays(dw, st);
    restore_clip_mac(saved_clip);
    SetPort(saved);
}

void sp_docwin_paint_mac(SpDocWindow *dw, const SpAppState *st, const char *phase_label)
{
    unsigned long bg = LabSurface();
    unsigned long fg = LabText();
    int cw, ch, y, x, ro, inner_w, inner_h;
    int status_w = SP_DOCWIN_STATUS_W;
    char sline[96];
    Rect clip_r;
    RgnHandle saved_clip;

    if (!dw || !dw->window || !st) return;
    ro = dw->ruler_offset;
    cw = dw->canvas_w;
    ch = dw->canvas_h;
    inner_w = cw + ro;
    inner_h = ch + ro;
    if (status_w > inner_w - 64) status_w = (inner_w > 64) ? (inner_w - 64) : 0;

    if (ro > 0) {
        draw_rulers(dw, st);
    }

    /* Skip expensive pasteboard/checkerboard/CopyBits/overlay work when only
     * rulers or the status bar were invalidated (e.g. idle cursor tracking). */
    SetRect(&clip_r, (short)ro, (short)ro, (short)(ro + cw), (short)(ro + ch));
    if (RectInRgn(&clip_r, ((GrafPtr)dw->window)->visRgn)) {
        /* Clip canvas drawing using GetClip/SetClip (safe on Classic + Carbon). */
        saved_clip = NewRgn();
        if (saved_clip) GetClip(saved_clip);
        ClipRect(&clip_r);

        /* Paint outer pasteboard with Classic theme surface so shrunk/cropped documents
           never leave stale pixels outside the current document bounds. */
        boxFill(ro, ro, cw, ch, bg);
        {
            int doc_vx0 = 0, doc_vy0 = 0, doc_vx1 = cw, doc_vy1 = ch;
            if (dw->is_engine_doc && st->doc_w > 0u && st->doc_h > 0u) {
                sp_docwin_doc_to_view(dw, 0, 0, &doc_vx0, &doc_vy0);
                sp_docwin_doc_to_view(dw, (int)st->doc_w, (int)st->doc_h, &doc_vx1, &doc_vy1);
                if (doc_vx0 < 0) doc_vx0 = 0;
                if (doc_vy0 < 0) doc_vy0 = 0;
                if (doc_vx1 > cw) doc_vx1 = cw;
                if (doc_vy1 > ch) doc_vy1 = ch;
            }
            if (doc_vx1 > doc_vx0 && doc_vy1 > doc_vy0) {
                boxFill(ro + doc_vx0, ro + doc_vy0, doc_vx1 - doc_vx0, doc_vy1 - doc_vy0, 0xF2F2F2u);
                for (y = doc_vy0; y < doc_vy1; y += 16) {
                    int bh = (y + 16 > doc_vy1) ? (doc_vy1 - y) : 16;
                    for (x = doc_vx0; x < doc_vx1; x += 16) {
                        if ((((x / 16) + (y / 16)) & 1) != 0) {
                            int bw = (x + 16 > doc_vx1) ? (doc_vx1 - x) : 16;
                            boxFill(ro + x, ro + y, bw, bh, 0xE4E4E4u);
                        }
                    }
                }
            }
        }

        if (dw->is_engine_doc && dw->use_surface && dw->surface_canvas.gworld) {
            Rect dst;
            int sw = (int)dw->surface_canvas.width;
            int sh = (int)dw->surface_canvas.height;
            if (sw > cw) sw = cw;
            if (sh > ch) sh = ch;
            SetRect(&dst, (short)ro, (short)ro, (short)(ro + sw), (short)(ro + sh));
            (void)SheepHybridCanvasBlit(&dw->surface_canvas, (GrafPtr)dw->window, &dst);
        } else if (dw->is_engine_doc && dw->gworld && dw->gw_has_pixels) {
            int32_t g_src_w = 0, g_src_h = 0;
            int dst_x0 = 0, dst_y0 = 0, dst_x1 = 0, dst_y1 = 0;
            if (sp_docwin_blit_bounds(dw, dw->gw_w, dw->gw_h, st->doc_w, st->doc_h,
                                      &g_src_w, &g_src_h, &dst_x0, &dst_y0, &dst_x1, &dst_y1)) {
                PixMapHandle pixels = GetGWorldPixMap(dw->gworld);
                if (pixels && LockPixels(pixels)) {
                    Rect src, dst;
                    CGrafPtr saved;
                    GDHandle dev;
                    RGBColor fgc, bgc;
                    SetRect(&src, 0, 0, (short)g_src_w, (short)g_src_h);
                    SetRect(&dst, (short)(ro + dst_x0), (short)(ro + dst_y0),
                            (short)(ro + dst_x1), (short)(ro + dst_y1));
                    GetGWorld(&saved, &dev);
                    GetForeColor(&fgc);
                    GetBackColor(&bgc);
                    /* Always reset ForeColor/BackColor around CopyBits (prevents Kaleidoscope tint!). */
                    ForeColor(blackColor);
                    BackColor(whiteColor);
                    CopyBits(&((GrafPtr)dw->gworld)->portBits,
                             &((GrafPtr)saved)->portBits,
                             &src, &dst, srcCopy, NULL);
                    RGBForeColor(&fgc);
                    RGBBackColor(&bgc);
                    UnlockPixels(pixels);
                }
            }
        } else if (!dw->is_engine_doc && st->doc_loaded && st->layer_count > 0) {
            /* Bottom-to-top order matching engine.rs: [0]=background, [layer_count-1]=top. */
            const SpLayer *bg_layer = &st->layers[0];
            const SpLayer *top_layer = &st->layers[st->layer_count - 1u];
            int inset = 24;
            int sw = cw - inset * 2;
            int sh = ch - inset * 2;
            if (bg_layer->visible && sw > 0 && sh > 0) {
                boxFill(ro + inset, ro + inset, sw, sh, 0x3b6fa8u);
            }
            if (top_layer->visible && sw > 40 && sh > 40) {
                unsigned long sr = (unsigned long)(220u * top_layer->opacity_pct / 100u + 59u * (100u - top_layer->opacity_pct) / 100u);
                unsigned long sg = (unsigned long)(92u * top_layer->opacity_pct / 100u + 111u * (100u - top_layer->opacity_pct) / 100u);
                unsigned long sb = (unsigned long)(64u * top_layer->opacity_pct / 100u + 168u * (100u - top_layer->opacity_pct) / 100u);
                boxFill(ro + inset + 24, ro + inset + 24, sw - 48, sh - 48, (sr << 16) | (sg << 8) | sb);
            }
        }

        draw_canvas_overlays(dw, st);

        if (saved_clip) {
            SetClip(saved_clip);
            DisposeRgn(saved_clip);
        }
    }

    /* Bottom-left Classic status strip inset left of horizontal scrollbar. */
    boxFill(0, inner_h, status_w, SP_DOCWIN_BAR_PX, bg);
    boxFill(0, inner_h, status_w, 1, shade);
    boxFill(status_w - 1, inner_h, 1, SP_DOCWIN_BAR_PX, shade);
    font(9, normal, fg);
    sp_docwin_format_status(dw, st, phase_label, sline, sizeof(sline));
    clipped(6, inner_h + 11, status_w - 10, sline);

    ForeColor(blackColor);
    BackColor(whiteColor);
    DrawControls(dw->window);
    DrawGrowIcon(dw->window);
}

/* Speedup #3: lightweight zoomed round-dab QuickDraw preview during StillDown(). */
static void stamp_round_dab_mac(int cx, int cy, int vsz)
{
    Rect oval;
    int r0 = vsz / 2;
    int r1 = vsz - r0;
    SetRect(&oval, (short)(cx - r0), (short)(cy - r0),
            (short)(cx + r1), (short)(cy + r1));
    if (vsz <= 2) PaintRect(&oval);
    else PaintOval(&oval);
}

void sp_docwin_draw_drag_dot_mac(SpDocWindow *dw, int vx, int vy, int brush_size,
                                 const uint8_t rgba[4])
{
    int vsz;
    GrafPtr saved;
    RgnHandle saved_clip;
    unsigned long col;
    int ro;
    if (!dw || !dw->window || !rgba) return;
    ro = dw->ruler_offset;
    vsz = sp_docwin_preview_view_diameter(brush_size, dw->zoom_pct);
    col = ((unsigned long)rgba[0] << 16) | ((unsigned long)rgba[1] << 8) | (unsigned long)rgba[2];
    GetPort(&saved);
    SetPort(dw->window);
    saved_clip = clip_to_canvas_mac(dw);
    color(col);
    stamp_round_dab_mac(vx + ro, vy + ro, vsz);
    ForeColor(blackColor);
    BackColor(whiteColor);
    restore_clip_mac(saved_clip);
    SetPort(saved);
}

void sp_docwin_draw_drag_seg_mac(SpDocWindow *dw, int vx0, int vy0, int vx1, int vy1,
                                 int brush_size, const uint8_t rgba[4])
{
    GrafPtr saved;
    RgnHandle saved_clip;
    unsigned long col;
    int vsz, ro, dx, dy, adx, ady, dist;
    if (!dw || !dw->window || !rgba) return;
    ro = dw->ruler_offset;
    vsz = sp_docwin_preview_view_diameter(brush_size, dw->zoom_pct);
    col = ((unsigned long)rgba[0] << 16) | ((unsigned long)rgba[1] << 8) | (unsigned long)rgba[2];
    GetPort(&saved);
    SetPort(dw->window);
    saved_clip = clip_to_canvas_mac(dw);
    color(col);
    if (vsz <= 2) {
        PenSize((short)vsz, (short)vsz);
        MoveTo((short)(vx0 + ro - vsz / 2), (short)(vy0 + ro - vsz / 2));
        LineTo((short)(vx1 + ro - vsz / 2), (short)(vy1 + ro - vsz / 2));
        PenNormal();
    } else {
        int step = (vsz / 6 > 1) ? (vsz / 6) : 1;
        int steps, i;
        dx = vx1 - vx0;
        dy = vy1 - vy0;
        adx = (dx < 0) ? -dx : dx;
        ady = (dy < 0) ? -dy : dy;
        dist = (adx > ady) ? adx : ady;
        steps = (dist + step - 1) / step;
        if (steps < 1) steps = 1;
        if (steps > 128) steps = 128;
        for (i = 1; i <= steps; ++i) {
            int cx = vx0 + (int)(((int64_t)dx * i) / steps);
            int cy = vy0 + (int)(((int64_t)dy * i) / steps);
            stamp_round_dab_mac(cx + ro, cy + ro, vsz);
        }
    }
    ForeColor(blackColor);
    BackColor(whiteColor);
    restore_clip_mac(saved_clip);
    SetPort(saved);
}

void sp_docwin_handle_scroll_mac(SpDocWindow *dw, const SpAppState *st,
                                 ControlHandle ctrl, short part)
{
    int step = 32;
    int page_x, page_y;
    if (!dw || !st || !ctrl) return;
    page_x = (dw->canvas_w > 64) ? (dw->canvas_w - 32) : 32;
    page_y = (dw->canvas_h > 64) ? (dw->canvas_h - 32) : 32;
    if (ctrl == dw->hscroll) {
        if (part == inUpButton) dw->scroll_x -= step;
        else if (part == inDownButton) dw->scroll_x += step;
        else if (part == inPageUp) dw->scroll_x -= page_x;
        else if (part == inPageDown) dw->scroll_x += page_x;
        else dw->scroll_x = (int)GetControlValue(ctrl);
    } else if (ctrl == dw->vscroll) {
        if (part == inUpButton) dw->scroll_y -= step;
        else if (part == inDownButton) dw->scroll_y += step;
        else if (part == inPageUp) dw->scroll_y -= page_y;
        else if (part == inPageDown) dw->scroll_y += page_y;
        else dw->scroll_y = (int)GetControlValue(ctrl);
    }
    sp_docwin_sync_scrollbars_mac(dw, st);
    sp_docwin_inval_canvas_mac(dw);
}

void sp_docwin_handle_zoom_mac(SpDocWindow *dw, const SpAppState *st,
                               Point where, short part)
{
    Rect screen;
    int target_w, target_h;
    if (!dw || !dw->window || !TrackBox(dw->window, where, part)) return;
    screen = qd.screenBits.bounds;
    if (part == inZoomIn) {
        target_w = (screen.right > 640) ? 576 : 560;
        target_h = (screen.bottom > 480) ? 492 : 392;
    } else {
        target_w = screen.right - 220;
        target_h = screen.bottom - 110;
        if (target_w < 560) target_w = 560;
        if (target_h < 392) target_h = 392;
    }
    sp_docwin_resize_mac(dw, st, target_w, target_h);
}

#endif /* !SP_HOST_TEST */
