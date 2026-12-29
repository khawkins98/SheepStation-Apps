#ifndef SHEEPPHOTO_DOCWIN_H
#define SHEEPPHOTO_DOCWIN_H

#include "SheepHybrid.h"
#include "sp_state.h"

#if !defined(SP_HOST_TEST)
#include <Multiverse.h>
#include "SheepHybridCanvas.h"
#include "shui_overlay.h"
#endif

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Resizable, scrollable, zoomable Classic Mac OS 9 document canvas window
 * for SheepPhoto with all 4 QuickDraw speedups:
 *   1. 2-inflight tile pipelining ring (SH_TILE_MAX_INFLIGHT == 2)
 *   2. Tile-rect-only InvalRect invalidation on arrival
 *   3. Fast 32-bit big-endian opaque pixel swizzle (sp_rgba8_to_qd_argb) +
 *      lightweight QuickDraw PaintOval/line drag preview during StillDown()
 *   4. Viewport-scaled engine rendering (view.setScale divisor 1..16)
 *
 * Strictly allocates a VIEWPORT-SIZED GWorld ONLY (never full doc_w x doc_h)
 * to stay comfortably inside the 16 MiB SIZE partition.
 *
 * Structural hook for M3 multi-document windows: SpDocWindow encapsulates
 * per-document window, GWorld, tile queue, inflight ring, and telemetry state.
 */

#define SP_TILE_QUEUE_MAX          64u
#define SP_LIVE_Q_CAP              64u
#define SP_DOCWIN_MAX_DOCS         4u
#define SP_MAX_TOTAL_GWORLD_BYTES  (6u * 1024u * 1024u)
#define SP_MAX_LASSO_POINTS        128u
#define SP_DOCWIN_BAR_PX           15
#define SP_DOCWIN_STATUS_W         216
#define SP_RULER_PX                16

typedef enum {
    SP_CROP_NONE = 0,
    SP_CROP_MOVE = 1,
    SP_CROP_NW   = 2,
    SP_CROP_N    = 3,
    SP_CROP_NE   = 4,
    SP_CROP_E    = 5,
    SP_CROP_SE   = 6,
    SP_CROP_S    = 7,
    SP_CROP_SW   = 8,
    SP_CROP_W    = 9
} SpCropHandle;

typedef struct {
    int active;
    int x0, y0, x1, y1; /* Half-open [x0, x1) x [y0, y1) in document coords. */
} SpCropState;

typedef struct {
    int32_t  x;
    int32_t  y;
    uint16_t w;
    uint16_t h;
} SpTileReq;

typedef struct {
    int      active;
    uint32_t req_id;
    uint32_t viewport_gen;
    uint32_t submit_ticks;
    uint32_t submit_seq;
    SpTileReq req;
} SpTileInflightSlot;

typedef struct {
    SpTileInflightSlot slots[SH_TILE_MAX_INFLIGHT];
    uint32_t count;
    uint32_t next_submit_seq;
} SpTileInflightRing;

typedef struct {
    uint32_t submit_ticks;
    uint32_t first_tile_ticks;
    uint32_t final_tile_ticks;
    uint32_t last_latency_ticks;
    uint32_t last_tile_count;
    uint32_t total_batches;
    uint32_t total_latency_ticks;
} SpTelemetry;

typedef struct {
    int active;
    int doc_id;
    int win_w;
    int win_h;
    int canvas_w;
    int canvas_h;
    int ruler_offset; /* 0 when rulers hidden, SP_RULER_PX (16) when shown. */
    int scroll_x;
    int scroll_y;
    int max_scroll_x;
    int max_scroll_y;
    int zoom_pct;
    uint32_t scale_num;
    uint32_t scale_den;
    int32_t  gw_origin_x;   /* Viewport GWorld top-left in scaled engine coords. */
    int32_t  gw_origin_y;
    int32_t  gw_scale_den;
    int is_engine_doc;
    uint32_t engine_handle;
    uint32_t engine_rev;
    uint32_t viewport_gen;

    /* Tile queue + 2-inflight pipelining ring. */
    SpTileReq tile_q[SP_TILE_QUEUE_MAX];
    int tile_q_head;
    int tile_q_tail;
    SpTileInflightRing inflight;

    /* Selection marching ants outline (from OP_SELECTION_OUTLINE). */
    SpSelOutline sel_outline;
    int sel_phase;

    /* Interactive Crop tool state (Return commits, Esc cancels). */
    SpCropState crop;

    /* Multi-document GWorld 6 MiB budget tracking. */
    uint32_t gw_bytes;
    uint32_t last_active_seq;
    int      gw_evicted;

    /* Per-document title cached for Window menu & mac title bar. */
    char     doc_title[SP_DOC_NAME_MAX];

    /* Latency telemetry (TickCount() submit -> final tile paint). */
    SpTelemetry telem;

#if !defined(SP_HOST_TEST)
    WindowPtr         window;
    ControlHandle     hscroll;
    ControlHandle     vscroll;
    GWorldPtr         gworld;
    int               gw_w;
    int               gw_h;
    int               gw_has_pixels;
    SheepHybridCanvas surface_canvas;
    uint32_t          surface_gen;
    int               surface_w;
    int               surface_h;
    int               surface_dirty;
    int               surface_fail_w;
    int               surface_fail_h;
    int               use_surface;
#endif
} SpDocWindow;

/* Pure-C11 coordinate transforms, scroll clamping, zoom-to-fit, and view.setScale. */
void sp_docwin_doc_to_view(const SpDocWindow *dw, int dx, int dy, int *out_vx, int *out_vy);
void sp_docwin_view_to_doc(const SpDocWindow *dw, int vx, int vy, int *out_dx, int *out_dy);
void sp_docwin_ruler_step(int zoom_pct, int *out_major_doc, int *out_minor_doc);
void sp_docwin_zoom_centered(SpDocWindow *dw, uint32_t doc_w, uint32_t doc_h,
                             int new_zoom_pct, int anchor_vx, int anchor_vy);
void sp_docwin_update_scroll_bounds(SpDocWindow *dw, uint32_t doc_w, uint32_t doc_h);
void sp_docwin_clamp_scroll(SpDocWindow *dw);
int  sp_docwin_fit_zoom_pct(uint32_t doc_w, uint32_t doc_h, int canvas_w, int canvas_h);
void sp_docwin_view_scale(int zoom_pct, uint32_t *out_num, uint32_t *out_den);
void sp_docwin_visible_doc_rect(const SpDocWindow *dw, uint32_t doc_w, uint32_t doc_h,
                                int32_t *out_x0, int32_t *out_y0,
                                int32_t *out_x1, int32_t *out_y1);
int  sp_docwin_tile_gworld_rect(const SpDocWindow *dw, const SpTileReq *tile,
                                int gw_w, int gw_h,
                                int32_t *out_gx, int32_t *out_gy,
                                int32_t *out_sx, int32_t *out_sy,
                                int32_t *out_cw, int32_t *out_ch);
void sp_docwin_tile_screen_rect(const SpDocWindow *dw, const SpTileReq *tile,
                                SpRect *out_rect);
void sp_docwin_format_status(const SpDocWindow *dw, const SpAppState *st,
                             const char *phase_label, char *out, size_t cap);

/* Pure-C11 2-inflight tile pipelining ring. */
void sp_tile_ring_reset(SpTileInflightRing *ring);
int  sp_tile_ring_has_room(const SpTileInflightRing *ring);
int  sp_tile_ring_push(SpTileInflightRing *ring, uint32_t req_id,
                       uint32_t viewport_gen, uint32_t now_ticks,
                       const SpTileReq *req);
int  sp_tile_ring_pop_match(SpTileInflightRing *ring, uint32_t req_id,
                            uint32_t viewport_gen, SpTileReq *out_req,
                            uint32_t *out_submit_ticks);
int  sp_tile_ring_peek_oldest(const SpTileInflightRing *ring, uint32_t viewport_gen,
                              SpTileReq *out_req, uint32_t *out_submit_ticks);
int  sp_tile_ring_pop_oldest(SpTileInflightRing *ring, SpTileReq *out_req,
                             uint32_t *out_submit_ticks);
int  sp_tile_ring_oldest_wait(const SpTileInflightRing *ring, uint32_t now_ticks,
                              uint32_t *out_ticks);

/* Pure-C11 telemetry helpers. */
void sp_telem_begin_batch(SpTelemetry *t, uint32_t now_ticks);
void sp_telem_note_tile(SpTelemetry *t, uint32_t now_ticks, int is_final_tile);

/* Pure-C11 tile queue helpers. */
void sp_docwin_reset_tiles(SpDocWindow *dw);
void sp_docwin_enqueue_tile(SpDocWindow *dw, int32_t x, int32_t y, uint16_t w, uint16_t h);
int  sp_docwin_dequeue_tile(SpDocWindow *dw, SpTileReq *out_req);
void sp_docwin_queue_visible_tiles(SpDocWindow *dw, uint32_t doc_w, uint32_t doc_h,
                                   int32_t d_x0, int32_t d_y0, int32_t d_x1, int32_t d_y1);

/* Pure-C11 selection/lasso/crop & multi-doc 6 MiB GWorld budget helpers. */
void sp_clamp_doc_point(int dx, int dy, uint32_t doc_w, uint32_t doc_h,
                        int *out_x, int *out_y);
int  sp_normalize_doc_rect(int x0, int y0, int x1, int y1,
                           uint32_t doc_w, uint32_t doc_h,
                           int *out_x, int *out_y, int *out_w, int *out_h);
size_t sp_lasso_simplify(const int (*in_pts)[2], size_t in_count,
                         uint32_t doc_w, uint32_t doc_h,
                         int (*out_pts)[2], size_t max_out);
int  sp_wire_fmt_select_lasso(char *out, size_t cap,
                              const int (*pts)[2], size_t count,
                              int anti_alias);
SpCropHandle sp_crop_hit_handle(const SpCropState *crop, const SpDocWindow *dw,
                                int vx, int vy);
void sp_crop_drag(SpCropState *crop, SpCropHandle handle,
                  int dx, int dy, uint32_t doc_w, uint32_t doc_h);
int  sp_crop_fmt_exec(const SpCropState *crop, char *out, size_t cap);
/* Returns index of oldest inactive doc with live GWorld to evict, or -1 if within budget. */
int  sp_docwin_plan_gworld_evict(const SpDocWindow *docs, uint32_t max_docs,
                                 uint32_t active_idx, uint32_t need_bytes,
                                 uint32_t budget_bytes);
/* Compute clamped GWorld source size and canvas destination view rect for [0,doc_w)x[0,doc_h). */
int  sp_docwin_blit_bounds(const SpDocWindow *dw, int gw_w, int gw_h,
                           uint32_t doc_w, uint32_t doc_h,
                           int32_t *out_src_w, int32_t *out_src_h,
                           int *out_vx0, int *out_vy0,
                           int *out_vx1, int *out_vy1);
typedef struct {
    float  pts[SP_LIVE_Q_CAP][3];
    size_t count;
} SpLivePaintQueue;

/* Clear stale marching ants outline when an inspect reply reports has_selection == 0.
 * Returns 1 if an active outline was cleared. */
int  sp_docwin_sync_selection_from_inspect(SpDocWindow *dw, int has_selection);

/* Pure-C11 live-paint point queue (deduplicates, decimates on full, preserves endpoints). */
void   sp_live_q_init(SpLivePaintQueue *q, float x, float y);
void   sp_live_q_push(SpLivePaintQueue *q, float x, float y);
size_t sp_live_q_take_chunk(SpLivePaintQueue *q, float (*out_pts)[3],
                            size_t max_pts, size_t *out_n);
int    sp_live_paint_allow_qd_preview(int is_eraser, int opacity, int flow);
int    sp_docwin_preview_view_diameter(int brush_size, int zoom_pct);

#if !defined(SP_HOST_TEST)
/* Classic Mac OS 9 zoomDocProc canvas window management. */
int  sp_docwin_create_mac(SpDocWindow *dw, const char *title, const SpLayout *layout);
int  sp_docwin_create_mac_stagger(SpDocWindow *dw, const char *title,
                                  const SpLayout *layout, int stagger_px);
void sp_docwin_set_active_chrome_mac(SpDocWindow *dw, int active);
void sp_docwin_set_title_mac(SpDocWindow *dw, const char *title);
void sp_docwin_dispose_mac(SpDocWindow *dw);
void sp_docwin_evict_gworld_mac(SpDocWindow *dw);
void sp_docwin_ensure_gworld_budget_mac(SpDocWindow *docs, uint32_t max_docs,
                                        uint32_t active_idx);
void sp_docwin_set_extra_gworld_bytes_mac(uint32_t extra_bytes);
void sp_docwin_set_overlay_mac(uint32_t doc_handle, const ShuiOverlay *ovl,
                               const ShuiGestureState *gs);
void sp_docwin_set_bezier_mac(uint32_t doc_handle, const ShuiBezierPath *bp);
void sp_docwin_resize_mac(SpDocWindow *dw, const SpAppState *st, int new_w, int new_h);
void sp_docwin_sync_scrollbars_mac(SpDocWindow *dw, const SpAppState *st);
void sp_docwin_ensure_gworld_mac(SpDocWindow *dw);
void sp_docwin_clear_checkerboard_mac(SpDocWindow *dw);
int  sp_docwin_blit_tile_mac(SpDocWindow *dw, const SpTileReq *req, const uint8_t *rgba);
void sp_docwin_inval_tile_mac(SpDocWindow *dw, const SpTileReq *req);
void sp_docwin_inval_status_mac(SpDocWindow *dw);
void sp_docwin_inval_canvas_mac(SpDocWindow *dw);
void sp_docwin_paint_mac(SpDocWindow *dw, const SpAppState *st, const char *phase_label);
int  sp_docwin_has_overlays_mac(const SpDocWindow *dw);
void sp_docwin_draw_overlays_mac(const SpDocWindow *dw, const SpAppState *st);
void sp_docwin_draw_marching_ants_mac(const SpDocWindow *dw);
void sp_docwin_xor_rect_mac(const SpDocWindow *dw, int x0, int y0, int x1, int y1);
void sp_docwin_xor_oval_mac(const SpDocWindow *dw, int x0, int y0, int x1, int y1);
void sp_docwin_xor_line_mac(const SpDocWindow *dw, int x0, int y0, int x1, int y1);
void sp_docwin_xor_poly_mac(const SpDocWindow *dw, const int (*pts)[2], size_t count);
void sp_docwin_set_rulers_mac(SpDocWindow *dw, const SpAppState *st, int visible);
void sp_docwin_inval_rulers_mac(SpDocWindow *dw);
void sp_docwin_draw_drag_dot_mac(SpDocWindow *dw, int vx, int vy, int brush_size,
                                 const uint8_t rgba[4]);
void sp_docwin_draw_drag_seg_mac(SpDocWindow *dw, int vx0, int vy0, int vx1, int vy1,
                                 int brush_size, const uint8_t rgba[4]);
void sp_docwin_handle_scroll_mac(SpDocWindow *dw, const SpAppState *st,
                                 ControlHandle ctrl, short part);
void sp_docwin_handle_zoom_mac(SpDocWindow *dw, const SpAppState *st,
                               Point where, short part);
#endif

#ifdef __cplusplus
}
#endif

#endif /* SHEEPPHOTO_DOCWIN_H */
