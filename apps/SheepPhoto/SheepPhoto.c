/*
 * SheepPhoto Classic Mac OS 9 PowerPC Workspace (Milestone 2).
 *
 * Modular C11 architecture running inside a 16 MiB SIZE partition on the
 * unchanged 1.0 SheepStation host:
 *   - sp_shell.c:     Appearance + floating palettes + suspend/resume + modal guards
 *   - sp_menus.c:     9-menu Classic bar + dynamic OP_SCHEMA submenus (<= 31 items)
 *   - sp_docwin.c:    zoomDocProc canvas + 4 QuickDraw speedups + viewport-only GWorld
 *   - sp_tools_ui.c:  2-column icon Tools palette + ColorPickerLib + Tool Options strip
 *   - sp_layers_ui.c: Layers (Blend Mode, coalesced Opacity, masks, groups) + History
 *   - sp_dialog.c:    Schema-driven movableDBoxProc dialogs + cooperative live Preview
 *   - sp_journal.c:   Atomic Save Copy (.pcraft) recovery invariants (preserved intact)
 */

#include "LabKit.h"
#include "Volume.h"
#include "LabSave.h"
#include "Platinum.h"
#include "SheepHybridCanvas.h"
#include "SheepHybridMac.h"
#include "shui_dock.h"
#include "shui_overlay.h"
#include "shui_types.h"
#include "sp_canvassize.h"
#include "sp_color_ui.h"
#include "sp_colorbal.h"
#include "sp_curves.h"
#include "sp_dialog.h"
#include "sp_docwin.h"
#include "sp_gallery.h"
#include "sp_huesat.h"
#include "sp_info_ui.h"
#include "sp_journal.h"
#include "sp_layers_ui.h"
#include "sp_levels.h"
#include "sp_m10.h"
#include "sp_menus.h"
#include "sp_shell.h"
#include "sp_state.h"
#include "sp_studios.h"
#include "sp_studios_ui.h"
#include "sp_tools_ui.h"

#include <stdio.h>
#include <string.h>

enum {
    SP_CREATOR              = 'ShPh',
    SP_DOC_TYPE             = 'PCrf',
    SP_JOURNAL_TYPE         = 'jrn1',
    SP_EDIT_TIMEOUT_TICKS   = 30u * 60u,
    SP_STREAM_TIMEOUT_TICKS = 120u * 60u
};

typedef enum {
    SP_EP_OFFLINE = 0,
    SP_EP_OPENING,
    SP_EP_CAPS_WAIT,
    SP_EP_UI_MANIFEST_WAIT,
    SP_EP_SCHEMA_WAIT,
    SP_EP_READY,
    SP_EP_DRAIN_TILES,
    SP_EP_OPEN_UPLOAD,
    SP_EP_OPEN_COMMIT,
    SP_EP_SUBMIT_WAIT,
    SP_EP_SEL_OUTLINE_WAIT,
    SP_EP_THUMB_WAIT,
    SP_EP_OVERLAY_WAIT,
    SP_EP_SAVE_WAIT_CREDIT,
    SP_EP_SAVE_STREAM,
    SP_EP_SAVE_COMMIT
} SpEnginePhase;

typedef enum {
    SP_DEF_NONE = 0,
    SP_DEF_OPEN = 1,
    SP_DEF_SAVE = 2
} SpDeferredOp;

/* Multi-document per-slot state table (SP_DOCWIN_MAX_DOCS == 4). */
static SpAppState      s_doc_states[SP_DOCWIN_MAX_DOCS];
static SpAppState     *s_cur_state = &s_doc_states[0];
#define s_state        (*s_cur_state)

static SpLayout        s_layout;
static SpSchemaCatalog s_schema;
static SpSchemaCatalog s_scratch_schema; /* Avoid ~61 KiB stack locals on Classic PPC32. */
static SpMenuModel     s_menu_model;
/* Static storage required on Classic PPC32 (~250-350 KiB; never on stack!). */
static ShuiManifest    s_ui_manifest;
static ShuiUiOps       s_ui_ops;
static int             s_ui_ops_ok = 0;
static int             s_ui_manifest_ok = 0;
static uint32_t        s_ui_manifest_bytes = 0u;
static char            s_ui_manifest_err[64];
static ULONGINT        s_last_status_tick = 0u;

/* Bounded live OP_THUMBNAIL GWorld cache (<= 53 KiB inside 6 MiB budget). */
static GWorldPtr       s_minimap_gw = NULL;
static int             s_minimap_w = 0;
static int             s_minimap_h = 0;
static uint32_t        s_minimap_done_rev = 0xFFFFFFFFu;
static uint32_t        s_minimap_done_handle = 0u;
static GWorldPtr       s_lthumb_gw[SP_MAX_LAYERS];
static uint64_t        s_lthumb_id[SP_MAX_LAYERS];
static int             s_lthumb_w[SP_MAX_LAYERS];
static int             s_lthumb_h[SP_MAX_LAYERS];
static uint32_t        s_lthumb_rev[SP_MAX_LAYERS];
static int             s_thumb_req_kind = 0; /* 0=none, 1=doc minimap, 2=layer */
static uint64_t        s_thumb_req_lid = 0u;
static uint32_t        s_thumb_req_rev = 0u;
static uint32_t        s_thumb_req_handle = 0u;

/* Static storage required on Classic PPC32 (69,376 B; NEVER on stack!). */
static ShuiOverlay      s_overlay;
static ShuiGestureState s_gesture;
/* M10 static off-stack models (NEVER on PPC32 stack!). */
static SpPathModel         s_path;
static ShuiBezierPath      s_bezier;
static SpActionsModel      s_actions;
static ShuiActionListState s_action_ui;
static char                s_action_json[24576];
static int                 s_pending_action_op = 0; /* 0=none,1=recStart,2=recStop,3=list */
static int                 s_pending_action_slot = -1;
static uint32_t            s_pending_action_handle = 0u;
static int                 s_pending_path_overlay = 0;
static int                 s_active_path_knot = -1;
static int                 s_active_path_handle = -1;
#define SP_ADJ_KIND_MAP_MAX 16
static struct {
    uint32_t       doc_handle;
    uint64_t       layer_id;
    SpAdjLayerKind kind;
} s_adj_kinds[SP_ADJ_KIND_MAP_MAX];
static int                 s_adj_kind_next = 0;
static int                 s_pending_add_adj_kind = -1;
static int                 s_pending_add_adj_slot = -1;
static uint32_t            s_pending_add_adj_handle = 0u;
static int              s_overlay_dirty = 1;
static uint32_t         s_overlay_req_handle = 0u;
static uint32_t         s_overlay_done_handle = 0u;
static uint32_t         s_overlay_done_rev = 0xFFFFFFFFu;
static int              s_overlay_tx_preview_pending = 0;
static int              s_spring_hand_active = 0;
static ULONGINT         s_poly_last_click_ticks = 0u;
static int              s_poly_last_vx = -9999;
static int              s_poly_last_vy = -9999;
static ShuiTransformDelta s_tx_base_delta;
static int              s_tx_has_base = 0;
static SheepHybridSession s_hybrid;
static SheepHybridStream  s_stream;
static SpCapsInfo      s_caps;
static int             s_caps_ok = 0;

static int             s_hybrid_online = 0;
static int             s_recovered_once = 0;
static int             s_reconnected_with_docs = 0;

static SpEnginePhase   s_engine_phase = SP_EP_OFFLINE;
static uint32_t        s_active_req_id = 0;
static uint32_t        s_active_edit_op = 0;
static uint32_t        s_active_edit_ui_rev = 0;
static int             s_active_edit_needs_inspect = 0;
static int             s_active_doc_slot_req = -1;
static uint32_t        s_active_doc_handle_req = 0;
static int             s_tile_doc_slot = -1;
static uint32_t        s_tile_doc_handle = 0;
static ULONGINT        s_phase_start_ticks = 0;
static ULONGINT        s_ants_ticks = 0;
static int             s_last_filter_idx = -1;
static int             s_pending_sel_refresh = 0;
static int             s_pending_inspect_refresh = 0;
static int             s_pending_inspect_slot = -1;
static uint32_t        s_pending_inspect_handle = 0;
static uint32_t        s_deferred_inspect_tick = 0u;
static int             s_deferred_inspect_slot = -1;
static uint32_t        s_deferred_inspect_handle = 0u;
static int             s_pending_blit_valid = 0;
static int             s_pending_blit_full = 0;
static uint32_t        s_pending_blit_handle = 0u;
static Rect            s_pending_blit_r;
static int             s_pending_preview_clear = 0;
static int             s_pending_preview_slot = -1;
static uint32_t        s_pending_preview_handle = 0;
static int             s_pending_promote_refresh = 0;
static int             s_pending_promote_slot = -1;
static uint32_t        s_pending_promote_handle = 0;
static int             s_closing_doc_promote = 0;
static int             s_stale_rev_retries = 0;
static int             s_pending_hist_for_modal = 0; /* 1=Levels, 2=Curves */
static int             s_pending_new_doc_slot = -1;
static int             s_pending_new_doc_name = 0;
static int             s_pending_new_doc_allocated = 0;
static int             s_clear_ink_on_tile_idle = 0;
static int             s_clear_ink_slot = -1;
static uint32_t        s_clear_ink_rev = 0;
static int             s_in_preview_modal = 0;
static int             s_pending_color_sample = 0;
static int             s_sample_target_bg = 0;

/* Deferred OP_DOC_CLOSE queue so closing a doc while busy never leaks an engine handle. */
static uint32_t        s_close_handles[8];
static int             s_close_q_head = 0;
static int             s_close_q_tail = 0;

/* Bounded FIFO OP_EXEC queue so clicking OK in Levels/Curves/Schema/Type dialogs,
   selections, or File > New while a preview/histogram/inspect op is in flight is
   NEVER silently dropped or overwritten! */
#define SP_EXEC_Q_MAX  4
typedef struct {
    int      slot;
    uint32_t handle;
    uint32_t len;
    char     json[2048];
    char     msg[64];
    int      is_new_doc;
    int      is_new_alloc;
    int      needs_inspect;
} SpPendingExec;

static SpPendingExec   s_exec_q[SP_EXEC_Q_MAX];
static int             s_exec_q_head = 0;
static int             s_exec_q_tail = 0;
static int             s_exec_q_count = 0;

/* Bounded static transfer buffers (zero multi-MiB guest allocations). */
static uint8_t s_resp_buf[SH_MAX_STREAM_RESP_BYTES];
static uint8_t s_tile_buf[SH_TILE_RGBA8_BYTES];
static char    s_req_json[8192];
static SpStrokeCollector s_stroke_col;
static char    s_last_exec_cmd[48];

/* Streaming Open / Import state (supports all 8 M1 import stream kinds). */
static short        s_open_ref = 0;
static uint32_t     s_open_kind = SP_STREAM_KIND_OPEN_PCRAFT;
static uint32_t     s_open_eof = 0;
static uint32_t     s_open_offset = 0;
static uint32_t     s_open_chunk_len = 0;
static int          s_open_chunk_staged = 0;
static int          s_open_after_connect = 0;
static int          s_open_doc_slot = -1;
static int          s_open_allocated_slot = 0;
static SpDeferredOp s_deferred_op = SP_DEF_NONE;
static char         s_open_name[SP_DOC_NAME_MAX];

/* Streaming atomic journaled Save Copy / Export state. */
static SpJournalTx  s_save_tx;
static uint32_t     s_save_kind = SP_STREAM_KIND_SAVE_PCRAFT;
static char         s_save_meta[256];
static uint32_t     s_save_meta_len = 0;
static int16_t      s_save_vref = 0;
static int32_t      s_save_par_id = 0;
static char         s_save_name[SP_JOURNAL_NAME_MAX];
static int          s_save_doc_slot = -1;
static uint32_t     s_save_doc_handle = 0;
static uint32_t     s_save_rev = 0;
static uint32_t     s_save_offset = 0;
static uint32_t     s_save_total = 0;
static int          s_save_grant_pending = 0;
static int          s_save_tx_started = 0;

/* Last save target context for Mac OS 9 SpJournalIO vtable. */
typedef struct {
    short vref;
    long  dir_id;
} MacFolderCtx;

static MacFolderCtx s_journal_folder;
static uint32_t     s_nonce_counter = 0;
static const char   kJournalPrefName[] = "SheepPhoto Save Journal";
static const char   kJournalTmpName[]  = "SheepPhoto Save Journal.tmp";

/* Pending Layers opacity slider buffer so final mouse-up is never dropped. */
static int      s_pending_op_valid = 0;
static int      s_pending_op_slot = -1;
static uint32_t s_pending_op_doc_handle = 0;
static uint64_t s_pending_op_layer_id = 0;
static int      s_pending_op_pct = 100;
static int      s_pending_op_final = 0;

/* Schema paging request tracking. */
static uint32_t     s_schema_offset = 0;

static void pascal_to_cstr(const unsigned char *p, char *dst, size_t cap)
{
    size_t n;
    if (!dst || cap == 0) return;
    if (!p) { dst[0] = '\0'; return; }
    n = (size_t)p[0];
    if (n >= cap) n = cap - 1u;
    if (n > 0) memcpy(dst, p + 1, n);
    dst[n] = '\0';
}

static uint32_t mac_next_nonce(void)
{
    ULONGINT secs = 0;
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Warray-bounds"
#endif
    GetDateTime(&secs);
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic pop
#endif
    s_nonce_counter++;
    return (uint32_t)TickCount() ^ (uint32_t)secs ^ (s_nonce_counter * 0x9E3779B1u);
}

/* --- Hybrid 1.1 surface and diagnostics helpers (1.0 tile fallback preserved) --- */

static int use_shm_surface(void)
{
    return s_hybrid_online &&
           s_hybrid.proto_minor >= SH_PROTO_V11_MINOR &&
           (s_hybrid.hello.caps_or_err & SH_CAP_SHM_SURFACE) != 0u;
}

static void format_hybrid_err(char *out, size_t cap, const char *prefix, uint16_t err_code)
{
    char diag[SH_MAX_DIAG_ERR_BYTES];
    uint32_t diag_len = 0u;
    uint16_t diag_code = 0u;
    memset(diag, 0, sizeof(diag));
    if (!out || cap == 0u) return;
    if (s_hybrid.proto_minor >= SH_PROTO_V11_MINOR &&
        s_hybrid.boot_epoch != 0u &&
        SheepHybridGetLastError(&s_hybrid, SheepHybridMacTransport(),
                                diag, (uint32_t)sizeof(diag), &diag_len, &diag_code) &&
        diag_len > 0u) {
        snprintf(out, cap, "%s (%u: %.64s).",
                 prefix ? prefix : "Engine error",
                 (unsigned)diag_code, diag);
        return;
    }
    snprintf(out, cap, "%s (%s).",
             prefix ? prefix : "Engine error",
             SheepHybridErrorName(err_code));
}

static void clamp_surface_dims(const SpDocWindow *dw, uint32_t *out_w, uint32_t *out_h)
{
    uint32_t w = (dw && dw->canvas_w > 0) ? (uint32_t)dw->canvas_w : 16u;
    uint32_t h = (dw && dw->canvas_h > 0) ? (uint32_t)dw->canvas_h : 16u;
    /* Match host NS_HYBRID_SURFACE_{MIN,MAX}_{W,H} ([16..1600] x [16..1200])
       so tiny or oversized windows never cause silent out_w/out_h mismatches. */
    if (w < 16u) w = 16u;
    if (h < 16u) h = 16u;
    if (w > 1600u) w = 1600u;
    if (h > 1200u) h = 1200u;
    if (out_w) *out_w = w;
    if (out_h) *out_h = h;
}

static int ensure_doc_surface(SpDocWindow *dw)
{
    const SheepHybridTransport *tr = SheepHybridMacTransport();
    uint32_t w = 0u, h = 0u, gen = 0u;
    if (!dw || !dw->window || !dw->is_engine_doc || !use_shm_surface() || !s_hybrid.open_ok) {
        return 0;
    }
    clamp_surface_dims(dw, &w, &h);
    if (dw->surface_fail_w == (int)w && dw->surface_fail_h == (int)h) {
        return 0;
    }
    if (!dw->surface_canvas.gworld) {
        if (!SheepHybridCanvasInit(&dw->surface_canvas, w, h)) {
            dw->surface_fail_w = (int)w;
            dw->surface_fail_h = (int)h;
            dw->use_surface = 0;
            sp_state_set_status(&s_state, "Surface GWorld alloc failed; using tiles.");
            return 0;
        }
        dw->surface_gen = 0u;
    } else if (dw->surface_canvas.width != w || dw->surface_canvas.height != h) {
        if (!SheepHybridCanvasResize(&dw->surface_canvas, w, h)) {
            dw->surface_fail_w = (int)w;
            dw->surface_fail_h = (int)h;
            dw->use_surface = 0;
            sp_state_set_status(&s_state, "Surface GWorld resize failed; using tiles.");
            return 0;
        }
        dw->surface_gen = 0u;
    }
    if (dw->surface_gen == 0u || dw->surface_w != (int)w || dw->surface_h != (int)h) {
        if (!SheepHybridSurfaceOpen(&s_hybrid, tr, w, h, &gen)) {
            char emsg[SP_STATUS_MAX];
            dw->surface_fail_w = (int)w;
            dw->surface_fail_h = (int)h;
            format_hybrid_err(emsg, sizeof(emsg), "Surface open failed", s_hybrid.last_err_code);
            sp_state_set_status(&s_state, emsg);
            dw->use_surface = 0;
            return 0;
        }
        dw->surface_gen = gen;
        dw->surface_canvas.surface_gen = gen;
        dw->surface_canvas.last_seq = 0u;
        dw->surface_w = (int)w;
        dw->surface_h = (int)h;
        dw->surface_dirty = 1;
    }
    dw->surface_fail_w = 0;
    dw->surface_fail_h = 0;
    dw->use_surface = 1;
    if (dw->gworld) {
        /* Release any legacy tile GWorld so surface mode never holds two full buffers. */
        DisposeGWorld(dw->gworld);
        dw->gworld = NULL;
        dw->gw_w = 0;
        dw->gw_h = 0;
        dw->gw_bytes = 0;
        dw->gw_has_pixels = 0;
    }
    return 1;
}

static void note_pending_blit(uint32_t handle, const Rect *dirty_canvas_rect)
{
    if (!s_pending_blit_valid || s_pending_blit_handle != handle) {
        s_pending_blit_valid = 1;
        s_pending_blit_handle = handle;
        if (dirty_canvas_rect) {
            s_pending_blit_full = 0;
            s_pending_blit_r = *dirty_canvas_rect;
        } else {
            s_pending_blit_full = 1;
        }
        return;
    }
    if (!dirty_canvas_rect) {
        s_pending_blit_full = 1;
    } else if (!s_pending_blit_full) {
        if (dirty_canvas_rect->left < s_pending_blit_r.left)
            s_pending_blit_r.left = dirty_canvas_rect->left;
        if (dirty_canvas_rect->top < s_pending_blit_r.top)
            s_pending_blit_r.top = dirty_canvas_rect->top;
        if (dirty_canvas_rect->right > s_pending_blit_r.right)
            s_pending_blit_r.right = dirty_canvas_rect->right;
        if (dirty_canvas_rect->bottom > s_pending_blit_r.bottom)
            s_pending_blit_r.bottom = dirty_canvas_rect->bottom;
    }
}

static int pump_doc_surface_rect(SpDocWindow *dw, const Rect *dirty_canvas_rect)
{
    const SheepHybridTransport *tr = SheepHybridMacTransport();
    PixMapHandle pm;
    Ptr base;
    uint32_t rowbytes, new_seq = 0u, out_w = 0u, out_h = 0u;
    int updated = 0, acq_ok = 0;
    if (!dw || !dw->window || !dw->is_engine_doc ||
        s_engine_phase != SP_EP_READY || !use_shm_surface()) {
        return 0;
    }
    if (!ensure_doc_surface(dw)) {
        return 0;
    }
    if (dw->surface_dirty) {
        uint32_t req_id = 0u;
        uint32_t sx = (dw->scroll_x > 0) ? (uint32_t)dw->scroll_x : 0u;
        uint32_t sy = (dw->scroll_y > 0) ? (uint32_t)dw->scroll_y : 0u;
        uint32_t zm = (dw->zoom_pct > 0) ? (uint32_t)dw->zoom_pct : 100u;
        note_pending_blit(dw->engine_handle, dirty_canvas_rect);
        if (!SheepHybridSurfaceRender(&s_hybrid, tr, dw->engine_handle,
                                      dw->surface_gen, sx, sy, zm, &req_id)) {
            char emsg[SP_STATUS_MAX];
            format_hybrid_err(emsg, sizeof(emsg), "Surface render failed", s_hybrid.last_err_code);
            sp_state_set_status(&s_state, emsg);
            return 0;
        }
        dw->surface_dirty = 0;
    }
    /* Acquire directly into locked GWorld matching SheepHybridCanvasAcquireAndBlit,
       but only CopyBits + redraw overlays when updated != 0 so idle ticks never wipe
       marching ants or other live QuickDraw overlays. */
    pm = dw->surface_canvas.gworld ? GetGWorldPixMap(dw->surface_canvas.gworld) : NULL;
    if (!pm || !LockPixels(pm)) {
        return 0;
    }
    base = GetPixBaseAddr(pm);
    rowbytes = (uint32_t)((unsigned short)(*pm)->rowBytes & 0x3FFFu);
    if (!base || rowbytes < dw->surface_canvas.width * 4u) {
        UnlockPixels(pm);
        return 0;
    }
    acq_ok = SheepHybridSurfaceAcquire(
        &s_hybrid, tr, dw->surface_canvas.surface_gen,
        (uint8_t *)base, rowbytes,
        dw->surface_canvas.width, dw->surface_canvas.height,
        dw->surface_canvas.last_seq,
        &new_seq, &out_w, &out_h, &updated);
    UnlockPixels(pm);
    if (!acq_ok ||
        (updated && (out_w != dw->surface_canvas.width || out_h != dw->surface_canvas.height))) {
        char emsg[SP_STATUS_MAX];
        format_hybrid_err(emsg, sizeof(emsg), "Surface acquire failed", s_hybrid.last_err_code);
        sp_state_set_status(&s_state, emsg);
        return 0;
    }
    if (updated) {
        Rect src_rect, dst_rect;
        GrafPtr saved_port;
        RgnHandle saved_clip;
        const Rect *use_rect = dirty_canvas_rect;
        int ro = dw->ruler_offset;
        int cw = (int)dw->surface_canvas.width;
        int ch = (int)dw->surface_canvas.height;
        int x0 = 0, y0 = 0, x1, y1;
        dw->surface_canvas.last_seq = new_seq;
        /* Union any earlier unblitted dirty rect whose wait expired before seq bumped. */
        if (s_pending_blit_valid && s_pending_blit_handle == dw->engine_handle) {
            if (s_pending_blit_full || !dirty_canvas_rect) {
                use_rect = NULL;
            } else {
                note_pending_blit(dw->engine_handle, dirty_canvas_rect);
                use_rect = &s_pending_blit_r;
            }
        }
        if (cw > dw->canvas_w) cw = dw->canvas_w;
        if (ch > dw->canvas_h) ch = dw->canvas_h;
        x1 = cw;
        y1 = ch;
        if (use_rect) {
            if (use_rect->left > x0) x0 = use_rect->left;
            if (use_rect->top > y0) y0 = use_rect->top;
            if (use_rect->right < x1) x1 = use_rect->right;
            if (use_rect->bottom < y1) y1 = use_rect->bottom;
        }
        if (x1 > x0 && y1 > y0) {
            SetRect(&src_rect, (short)x0, (short)y0, (short)x1, (short)y1);
            SetRect(&dst_rect, (short)(ro + x0), (short)(ro + y0),
                    (short)(ro + x1), (short)(ro + y1));
            GetPort(&saved_port);
            SetPort(dw->window);
            saved_clip = NewRgn();
            if (saved_clip) {
                GetClip(saved_clip);
                ClipRect(&dst_rect);
            }
            if (use_rect) {
                PixMapHandle bpm = GetGWorldPixMap(dw->surface_canvas.gworld);
                if (bpm && LockPixels(bpm)) {
                    RGBColor sfg, sbg;
                    GetForeColor(&sfg);
                    GetBackColor(&sbg);
                    ForeColor(blackColor);
                    BackColor(whiteColor);
                    CopyBits(&((GrafPtr)dw->surface_canvas.gworld)->portBits,
                             &((GrafPtr)dw->window)->portBits,
                             &src_rect, &dst_rect, srcCopy, NULL);
                    RGBForeColor(&sfg);
                    RGBBackColor(&sbg);
                    UnlockPixels(bpm);
                }
            } else {
                (void)SheepHybridCanvasBlit(&dw->surface_canvas, (GrafPtr)dw->window, &dst_rect);
            }
            if (saved_clip) {
                SetClip(saved_clip);
                DisposeRgn(saved_clip);
            }
            SetPort(saved_port);
        }
        if (s_pending_blit_valid && s_pending_blit_handle == dw->engine_handle) {
            s_pending_blit_valid = 0;
            s_pending_blit_full = 0;
            s_pending_blit_handle = 0u;
        }
        if (!use_rect || sp_docwin_has_overlays_mac(dw)) {
            sp_docwin_draw_overlays_mac(dw, &s_state);
        }
    }
    return 1;
}

static int pump_doc_surface(SpDocWindow *dw)
{
    return pump_doc_surface_rect(dw, NULL);
}

/* --- Mac OS 9 File Manager adapter for sp_journal (preserved intact) --- */

static OSErr mac_make_spec(const MacFolderCtx *ctx, const char *name, FSSpec *out)
{
    Str255 pname;
    LabPString(pname, name);
    return FSMakeFSSpec(ctx->vref, ctx->dir_id, pname, out);
}

static OSErr mac_journal_named_spec(int create_dir, const char *name, FSSpec *out)
{
    short vref = 0;
    LONGINT dir_id = 0;
    Str255 pname;
    OSErr e = FindFolder(-32768, kPreferencesFolderType, (Boolean)create_dir, &vref, &dir_id);
    if (e) return e;
    LabPString(pname, name);
    return FSMakeFSSpec(vref, dir_id, pname, out);
}

static OSErr mac_journal_spec(int create_dir, FSSpec *out)
{
    return mac_journal_named_spec(create_dir, kJournalPrefName, out);
}

static int mac_j_bind_target(void *user, int16_t vref_num, int32_t par_id)
{
    MacFolderCtx *ctx = (MacFolderCtx *)user;
    HParamBlockRec vol_pb;
    CInfoPBRec cat_pb;
    memset(&vol_pb, 0, sizeof(vol_pb));
    vol_pb.volumeParam.ioVRefNum = vref_num;
    if (PBHGetVInfoSync(&vol_pb) != noErr || sheepkit_is_ejected(&vol_pb)) return SP_JE_IO;
    memset(&cat_pb, 0, sizeof(cat_pb));
    cat_pb.dirInfo.ioVRefNum = vref_num;
    cat_pb.dirInfo.ioDrDirID = par_id;
    cat_pb.dirInfo.ioFDirIndex = -1;
    if (PBGetCatInfoSync(&cat_pb) != noErr || (cat_pb.dirInfo.ioFlAttrib & 0x10) == 0) {
        return SP_JE_IO;
    }
    ctx->vref = vref_num;
    ctx->dir_id = par_id;
    return SP_JE_OK;
}

static int mac_j_free_space(void *user, const char *dir, uint64_t *out_bytes)
{
    const MacFolderCtx *ctx = (const MacFolderCtx *)user;
    HParamBlockRec pb;
    (void)dir;
    memset(&pb, 0, sizeof(pb));
    pb.volumeParam.ioVRefNum = ctx->vref;
    if (PBHGetVInfoSync(&pb) != noErr || sheepkit_is_ejected(&pb)) return SP_JE_IO;
    if (pb.volumeParam.ioVAtrb & 0x8080) return SP_JE_IO;
    *out_bytes = (uint64_t)(uint32_t)pb.volumeParam.ioVFrBlk *
                 (uint64_t)(uint32_t)pb.volumeParam.ioVAlBlkSiz;
    return SP_JE_OK;
}

static int mac_j_exists(void *user, const char *dir, const char *name,
                        int *out_exists, uint64_t *out_size)
{
    const MacFolderCtx *ctx = (const MacFolderCtx *)user;
    FSSpec spec;
    OSErr e, ce;
    short ref = 0;
    LONGINT len = 0;
    (void)dir;
    *out_exists = 0; *out_size = 0;
    e = mac_make_spec(ctx, name, &spec);
    if (e == fnfErr) return SP_JE_OK;
    if (e != noErr) return SP_JE_IO;
    *out_exists = 1;
    e = FSpOpenDF(&spec, fsRdPerm, &ref);
    if (e != noErr) return SP_JE_IO;
    e = GetEOF(ref, &len);
    ce = FSClose(ref);
    if (e != noErr || ce != noErr || len < 0) return SP_JE_IO;
    *out_size = (uint64_t)len;
    return SP_JE_OK;
}

static int mac_j_temp_create(void *user, const char *dir, const char *temp_name)
{
    const MacFolderCtx *ctx = (const MacFolderCtx *)user;
    FSSpec spec;
    OSErr e;
    (void)dir;
    e = mac_make_spec(ctx, temp_name, &spec);
    if (e != noErr && e != fnfErr) return SP_JE_IO;
    e = FSpCreate(&spec, SP_CREATOR, SP_DOC_TYPE, smSystemScript);
    if (e == dskFulErr) return SP_JE_DISK_FULL;
    if (e == dupFNErr) return SP_JE_DUP_DEST;
    return (e == noErr) ? SP_JE_OK : SP_JE_IO;
}

static int mac_j_temp_write(void *user, const char *dir, const char *temp_name,
                            uint64_t offset, const uint8_t *data, uint32_t len)
{
    const MacFolderCtx *ctx = (const MacFolderCtx *)user;
    FSSpec spec;
    short ref = 0;
    LONGINT n = (LONGINT)len;
    OSErr e, ce;
    (void)dir;
    e = mac_make_spec(ctx, temp_name, &spec);
    if (e != noErr) return SP_JE_IO;
    e = FSpOpenDF(&spec, fsWrPerm, &ref);
    if (e != noErr) return SP_JE_IO;
    e = SetFPos(ref, fsFromStart, (long)offset);
    if (e == noErr) e = FSWrite(ref, &n, data);
    ce = FSClose(ref);
    if (e == dskFulErr || ce == dskFulErr) return SP_JE_DISK_FULL;
    if (e != noErr || ce != noErr || n != (LONGINT)len) return SP_JE_IO;
    return SP_JE_OK;
}

static int mac_j_temp_flush(void *user, const char *dir, const char *temp_name)
{
    const MacFolderCtx *ctx = (const MacFolderCtx *)user;
    (void)dir; (void)temp_name;
    return (FlushVol(NULL, ctx->vref) == noErr) ? SP_JE_OK : SP_JE_IO;
}

static int mac_j_temp_read(void *user, const char *dir, const char *temp_name,
                           uint64_t offset, uint8_t *dst, uint32_t want,
                           uint32_t *out_got)
{
    const MacFolderCtx *ctx = (const MacFolderCtx *)user;
    FSSpec spec;
    short ref = 0;
    LONGINT n = (LONGINT)want;
    OSErr e, ce;
    (void)dir;
    e = mac_make_spec(ctx, temp_name, &spec);
    if (e != noErr) return SP_JE_IO;
    e = FSpOpenDF(&spec, fsRdPerm, &ref);
    if (e != noErr) return SP_JE_IO;
    e = SetFPos(ref, fsFromStart, (long)offset);
    if (e == noErr) e = FSRead(ref, &n, dst);
    ce = FSClose(ref);
    if ((e != noErr && e != eofErr) || ce != noErr) return SP_JE_IO;
    *out_got = (uint32_t)n;
    return SP_JE_OK;
}

static int mac_j_file_hash_sha256(void *user, const char *dir, const char *name,
                                  uint64_t *out_size, uint8_t out_sha256[32])
{
    const MacFolderCtx *ctx = (const MacFolderCtx *)user;
    FSSpec spec;
    short ref = 0;
    LONGINT eof_len = 0;
    uint64_t offset = 0;
    uint8_t chunk[4096];
    SheepHybridSha256Ctx hctx;
    OSErr e, ce;
    (void)dir;
    e = mac_make_spec(ctx, name, &spec);
    if (e != noErr) return SP_JE_IO;
    e = FSpOpenDF(&spec, fsRdPerm, &ref);
    if (e != noErr) return SP_JE_IO;
    e = GetEOF(ref, &eof_len);
    if (e != noErr || eof_len < 0) { (void)FSClose(ref); return SP_JE_IO; }
    SheepHybridSha256Init(&hctx);
    while (offset < (uint64_t)eof_len) {
        uint64_t rem = (uint64_t)eof_len - offset;
        LONGINT want = (rem > (uint64_t)sizeof(chunk)) ? (LONGINT)sizeof(chunk) : (LONGINT)rem;
        LONGINT got = want;
        e = FSRead(ref, &got, chunk);
        if ((e != noErr && !(e == eofErr && offset + (uint64_t)got == (uint64_t)eof_len)) || got <= 0) {
            (void)FSClose(ref);
            return SP_JE_IO;
        }
        SheepHybridSha256Update(&hctx, chunk, (size_t)got);
        offset += (uint64_t)got;
    }
    ce = FSClose(ref);
    if (ce != noErr) return SP_JE_IO;
    SheepHybridSha256Final(&hctx, out_sha256);
    *out_size = (uint64_t)eof_len;
    return SP_JE_OK;
}

static int mac_j_temp_delete(void *user, const char *dir, const char *temp_name)
{
    const MacFolderCtx *ctx = (const MacFolderCtx *)user;
    FSSpec spec;
    OSErr e;
    (void)dir;
    e = mac_make_spec(ctx, temp_name, &spec);
    if (e == fnfErr) return SP_JE_OK;
    if (e != noErr) return SP_JE_IO;
    e = FSpDelete(&spec);
    return (e == noErr || e == fnfErr) ? SP_JE_OK : SP_JE_IO;
}

static int mac_j_rename_excl(void *user, const char *dir,
                             const char *temp_name, const char *dest_name)
{
    const MacFolderCtx *ctx = (const MacFolderCtx *)user;
    FSSpec src, dst;
    Str255 dname;
    OSErr e;
    (void)dir;
    e = mac_make_spec(ctx, dest_name, &dst);
    if (e == noErr) return SP_JE_DUP_DEST;
    if (e != fnfErr) return SP_JE_IO;
    e = mac_make_spec(ctx, temp_name, &src);
    if (e != noErr) return SP_JE_IO;
    LabPString(dname, dest_name);
    e = FSpRename(&src, dname);
    if (e == dupFNErr) return SP_JE_DUP_DEST;
    if (e != noErr) return SP_JE_IO;
    (void)FlushVol(NULL, ctx->vref);
    return SP_JE_OK;
}

static int mac_j_write_rec(void *user, const uint8_t record[SP_JOURNAL_RECORD_SIZE])
{
    FSSpec tmp, live;
    Str255 live_name;
    short ref = 0;
    LONGINT n = (LONGINT)SP_JOURNAL_RECORD_SIZE;
    OSErr e, ce, live_err;
    (void)user;
    e = mac_journal_named_spec(1, kJournalTmpName, &tmp);
    if (e != noErr && e != fnfErr) return SP_JE_IO;
    if (e == noErr) (void)FSpDelete(&tmp);
    e = FSpCreate(&tmp, SP_CREATOR, SP_JOURNAL_TYPE, smSystemScript);
    if (e != noErr) return (e == dskFulErr) ? SP_JE_DISK_FULL : SP_JE_IO;
    e = FSpOpenDF(&tmp, fsWrPerm, &ref);
    if (e != noErr) { (void)FSpDelete(&tmp); return SP_JE_IO; }
    e = FSWrite(ref, &n, record);
    ce = FSClose(ref);
    if (e == dskFulErr || ce == dskFulErr) { (void)FSpDelete(&tmp); return SP_JE_DISK_FULL; }
    if (e != noErr || ce != noErr || n != (LONGINT)SP_JOURNAL_RECORD_SIZE) {
        (void)FSpDelete(&tmp); return SP_JE_IO;
    }
    if (FlushVol(NULL, tmp.vRefNum) != noErr) { (void)FSpDelete(&tmp); return SP_JE_IO; }
    live_err = mac_journal_spec(0, &live);
    if (live_err == fnfErr) {
        LabPString(live_name, kJournalPrefName);
        e = FSpRename(&tmp, live_name);
        if (e != noErr) { (void)FSpDelete(&tmp); return SP_JE_IO; }
    } else if (live_err == noErr) {
        e = FSpExchangeFiles(&tmp, &live);
        if (e != noErr) { (void)FSpDelete(&tmp); return SP_JE_IO; }
        (void)FSpDelete(&tmp);
    } else {
        (void)FSpDelete(&tmp); return SP_JE_IO;
    }
    (void)FlushVol(NULL, tmp.vRefNum);
    return SP_JE_OK;
}

static int mac_j_read_rec(void *user, uint8_t out_record[SP_JOURNAL_RECORD_SIZE],
                          int *out_present)
{
    FSSpec spec;
    short ref = 0;
    LONGINT len = 0, n = (LONGINT)SP_JOURNAL_RECORD_SIZE;
    OSErr e, ce;
    (void)user;
    *out_present = 0;
    e = mac_journal_spec(0, &spec);
    if (e == fnfErr) return SP_JE_OK;
    if (e != noErr) return SP_JE_IO;
    e = FSpOpenDF(&spec, fsRdPerm, &ref);
    if (e != noErr) return SP_JE_IO;
    e = GetEOF(ref, &len);
    if (e != noErr) { (void)FSClose(ref); return SP_JE_IO; }
    *out_present = 1;
    if (len != (LONGINT)SP_JOURNAL_RECORD_SIZE) {
        (void)FSClose(ref);
        memset(out_record, 0, SP_JOURNAL_RECORD_SIZE);
        return SP_JE_OK;
    }
    e = FSRead(ref, &n, out_record);
    ce = FSClose(ref);
    if (e != noErr || ce != noErr || n != (LONGINT)SP_JOURNAL_RECORD_SIZE) return SP_JE_IO;
    return SP_JE_OK;
}

static int mac_j_clear_rec(void *user)
{
    FSSpec spec;
    OSErr e;
    (void)user;
    e = mac_journal_spec(0, &spec);
    if (e == fnfErr) return SP_JE_OK;
    if (e != noErr) return SP_JE_IO;
    e = FSpDelete(&spec);
    return (e == noErr || e == fnfErr) ? SP_JE_OK : SP_JE_IO;
}

static const SpJournalIO kMacJournalIO = {
    &s_journal_folder, mac_j_bind_target, mac_j_free_space, mac_j_exists,
    mac_j_temp_create, mac_j_temp_write, mac_j_temp_flush, mac_j_temp_read,
    mac_j_file_hash_sha256, mac_j_temp_delete, mac_j_rename_excl,
    mac_j_write_rec, mac_j_read_rec, mac_j_clear_rec
};

/* --- Helpers --- */

static int is_engine_ready(void *user)
{
    (void)user;
    return (s_hybrid_online && s_hybrid.open_ok &&
            s_engine_phase != SP_EP_OFFLINE &&
            s_engine_phase != SP_EP_OPENING) ? 1 : 0;
}

static const char *get_phase_label(void *user)
{
    (void)user;
    switch (s_engine_phase) {
    case SP_EP_OFFLINE:          return "Local";
    case SP_EP_OPENING:          return "Connecting...";
    case SP_EP_CAPS_WAIT:        return "Caps...";
    case SP_EP_UI_MANIFEST_WAIT: return "Manifest...";
    case SP_EP_SCHEMA_WAIT:      return "Schema...";
    case SP_EP_OPEN_UPLOAD:      return "Importing...";
    case SP_EP_OPEN_COMMIT:      return "Decoding...";
    case SP_EP_SUBMIT_WAIT:
    case SP_EP_SEL_OUTLINE_WAIT: return "Working...";
    case SP_EP_THUMB_WAIT:
    case SP_EP_OVERLAY_WAIT:     return s_state.dirty ? "Modified" : "Ready";
    case SP_EP_SAVE_WAIT_CREDIT:
    case SP_EP_SAVE_STREAM:
    case SP_EP_SAVE_COMMIT:      return "Saving...";
    case SP_EP_DRAIN_TILES:      return "Rendering...";
    case SP_EP_READY:
    default: {
        SpDocWindow *dw = sp_shell_active_doc_mac();
        if (s_state.status_sticky_ticks > 0u && s_state.status[0]) {
            return s_state.status;
        }
        if (dw && (dw->inflight.count > 0 || dw->tile_q_head != dw->tile_q_tail)) {
            return "Rendering...";
        }
        return s_state.dirty ? "Modified" : "Ready";
    }
    }
}

static void rebuild_menus_from_schema(void)
{
    const char *titles[SP_DOCWIN_MAX_DOCS];
    int slots[SP_DOCWIN_MAX_DOCS];
    uint32_t n = sp_shell_list_open_docs_mac(titles, slots);
    (void)sp_menus_build_model_ex(&s_menu_model, &s_schema, &s_state,
                                  titles, slots, n, sp_shell_active_doc_idx_mac());
    sp_menus_install_mac(&s_menu_model);
    sp_tools_ui_ensure_menus_mac();
    sp_layers_ui_ensure_menus_mac();
    sp_shell_sync_menus_mac();
}

static void close_open_file(void)
{
    if (s_open_ref != 0) {
        FSClose(s_open_ref);
        s_open_ref = 0;
    }
    s_open_eof = 0;
    s_open_offset = 0;
    s_open_chunk_len = 0;
    s_open_chunk_staged = 0;
    s_open_after_connect = 0;
}

static void queue_visible_for_doc(SpDocWindow *dw, int32_t dx0, int32_t dy0, int32_t dx1, int32_t dy1)
{
    int aidx = sp_shell_active_doc_idx_mac();
    if (!dw || !dw->is_engine_doc || dw->engine_handle == 0 || !s_hybrid.open_ok) return;
    if (use_shm_surface()) {
        dw->surface_dirty = 1;
        return;
    }
    if (aidx >= 0) {
        sp_docwin_ensure_gworld_budget_mac(sp_shell_doc_slot_mac(0), SP_DOCWIN_MAX_DOCS, (uint32_t)aidx);
    }
    sp_docwin_ensure_gworld_mac(dw);
    sp_telem_begin_batch(&dw->telem, (uint32_t)TickCount());
    sp_docwin_queue_visible_tiles(dw, s_state.doc_w, s_state.doc_h, dx0, dy0, dx1, dy1);
}

static void queue_all_visible(SpDocWindow *dw)
{
    if (!dw) return;
    sp_docwin_reset_tiles(dw);
    if (use_shm_surface()) {
        dw->surface_dirty = 1;
        return;
    }
    queue_visible_for_doc(dw, 0, 0, (int32_t)s_state.doc_w, (int32_t)s_state.doc_h);
}

/* Helper: validate a captured (slot, expected_handle) pair is still live. */
static SpDocWindow *resolve_live_slot(int slot, uint32_t expected_handle, SpAppState **out_st)
{
    SpDocWindow *dw;
    if (slot < 0 || slot >= (int)SP_DOCWIN_MAX_DOCS) return NULL;
    dw = sp_shell_doc_slot_mac((uint32_t)slot);
    if (!dw || !dw->active) return NULL;
    if (expected_handle != 0u && (!dw->is_engine_doc || dw->engine_handle != expected_handle)) {
        return NULL;
    }
    if (out_st) *out_st = &s_doc_states[slot];
    return dw;
}

static void queue_doc_close(uint32_t handle)
{
    int next_tail;
    if (handle == 0u || !s_hybrid_online || !s_hybrid.open_ok) return;
    next_tail = (s_close_q_tail + 1) % 8;
    if (next_tail == s_close_q_head) return;
    s_close_handles[s_close_q_tail] = handle;
    s_close_q_tail = next_tail;
}

static int flush_doc_close_queue(void)
{
    uint32_t handle, req_id = 0;
    if (s_engine_phase != SP_EP_READY || s_close_q_head == s_close_q_tail) return 0;
    if (!s_hybrid_online || !s_hybrid.open_ok) {
        s_close_q_head = s_close_q_tail;
        return 0;
    }
    handle = s_close_handles[s_close_q_head];
    s_close_q_head = (s_close_q_head + 1) % 8;
    if (handle == 0u) return 0;
    if (!SheepHybridSubmit(&s_hybrid, SheepHybridMacTransport(), handle, 0u, SP_OP_DOC_CLOSE,
                           0u, 0u, &req_id)) {
        return 0;
    }
    s_active_req_id = req_id;
    s_active_edit_op = SP_OP_DOC_CLOSE;
    s_active_doc_slot_req = -1;
    s_active_doc_handle_req = handle;
    s_engine_phase = SP_EP_SUBMIT_WAIT;
    s_phase_start_ticks = TickCount();
    return 1;
}

/* HYBRID_EVT_TILE_FRAME carries tile_seq (not req_id) and no (x,y) header in ABI v1.0,
   so keep at most 1 tile in flight per viewport to guarantee zero tile swaps. */
#define SP_APP_TILE_MAX_INFLIGHT 1u

static void pump_tile_requests(SpDocWindow *dw)
{
    int aidx = sp_shell_active_doc_idx_mac();
    if (!dw || s_engine_phase != SP_EP_READY || !dw->is_engine_doc || aidx < 0) return;
    if (s_tile_doc_slot >= 0 && (s_tile_doc_slot != aidx || s_tile_doc_handle != dw->engine_handle)) {
        /* Never mix tiles from two different engine handles in flight at once. */
        SpDocWindow *old_dw = resolve_live_slot(s_tile_doc_slot, s_tile_doc_handle, NULL);
        if (old_dw && old_dw->inflight.count > 0) return;
    }
    while (dw->inflight.count < SP_APP_TILE_MAX_INFLIGHT &&
           sp_tile_ring_has_room(&dw->inflight)) {
        SpTileReq req;
        uint32_t req_id = 0;
        if (!sp_docwin_dequeue_tile(dw, &req)) break;
        if (!SheepHybridRequestTile(&s_hybrid, SheepHybridMacTransport(), dw->engine_handle,
                                    req.x, req.y, req.w, req.h, &req_id)) {
            sp_docwin_reset_tiles(dw);
            sp_state_set_status(&s_state, "Tile request failed; edits preserved.");
            sp_shell_refresh_all_mac();
            return;
        }
        s_tile_doc_slot = aidx;
        s_tile_doc_handle = dw->engine_handle;
        (void)sp_tile_ring_push(&dw->inflight, req_id, dw->viewport_gen,
                                (uint32_t)TickCount(), &req);
    }
}

static int on_tile_frame(void *user, uint32_t viewport_gen, uint32_t tile_seq,
                         const uint8_t *pixels, uint32_t byte_len)
{
    SpAppState *tst = NULL;
    SpDocWindow *dw = resolve_live_slot(s_tile_doc_slot, s_tile_doc_handle, &tst);
    SpTileReq req;
    uint32_t sub_ticks = 0;
    int is_final;
    (void)user;
    (void)SheepHybridAckTile(&s_hybrid, SheepHybridMacTransport(), viewport_gen, tile_seq, NULL);
    /* Discard late frames if the requesting doc was closed or its handle changed. */
    if (!dw || !tst || dw->inflight.count == 0) return 1;

    /* Discard frames from superseded viewport generations without touching live slots. */
    if (viewport_gen != dw->viewport_gen) return 1;

    /* Broker TILE_FRAME reports tile_seq (not req_id) in FIFO order; peek oldest
       by monotonic submit_seq and verify byte_len before popping. */
    if (!sp_tile_ring_peek_oldest(&dw->inflight, viewport_gen, &req, &sub_ticks)) {
        return 1;
    }
    if (byte_len != (uint32_t)req.w * (uint32_t)req.h * 4u) {
        return 1;
    }
    if (!sp_tile_ring_pop_oldest(&dw->inflight, &req, &sub_ticks)) {
        return 1;
    }

    (void)sp_docwin_blit_tile_mac(dw, &req, pixels);
    is_final = (dw->inflight.count == 0 && dw->tile_q_head == dw->tile_q_tail);
    sp_telem_note_tile(&dw->telem, (uint32_t)TickCount(), is_final);

    /* Speedup #2: invalidate ONLY this tile's screen rect (never refresh_all!). */
    sp_docwin_inval_tile_mac(dw, &req);
    if (is_final) {
        sp_docwin_inval_status_mac(dw);
        if (s_clear_ink_on_tile_idle && s_clear_ink_slot == s_tile_doc_slot) {
            (void)sp_ink_clear_if_rev_matches(&tst->ink, s_clear_ink_rev);
            s_clear_ink_on_tile_idle = 0;
            s_clear_ink_slot = -1;
        }
        s_tile_doc_slot = -1;
        s_tile_doc_handle = 0;
    }
    return 1;
}

static void bump_and_clear_inflight(SpDocWindow *dw, SpAppState *dst)
{
    uint32_t vp_gen = 0;
    uint16_t vp_w, vp_h;
    SpAppState *st = dst ? dst : &s_state;
    if (!dw) return;
    sp_docwin_reset_tiles(dw);
    if (use_shm_surface()) {
        dw->surface_dirty = 1;
        return;
    }
    if (s_hybrid_online && s_hybrid.open_ok && dw->is_engine_doc &&
        st->doc_w > 0u && st->doc_h > 0u) {
        vp_w = (uint16_t)((st->doc_w > 65535u) ? 65535u : st->doc_w);
        vp_h = (uint16_t)((st->doc_h > 65535u) ? 65535u : st->doc_h);
        if (SheepHybridOpenViewport(&s_hybrid, SheepHybridMacTransport(),
                                    vp_w, vp_h, SH_TILE_SIZE,
                                    SP_APP_TILE_MAX_INFLIGHT, &vp_gen)) {
            dw->viewport_gen = vp_gen;
        } else {
            /* Keep local generation synced with broker; never increment blindly. */
            dw->viewport_gen = s_hybrid.viewport_gen;
            sp_state_set_status(st, "Viewport reopen failed; keeping current gen.");
        }
    }
}

static void clear_exec_queue_for_slot(int slot)
{
    SpPendingExec kept[SP_EXEC_Q_MAX];
    int n = 0, i;
    for (i = 0; i < s_exec_q_count; ++i) {
        int idx = (s_exec_q_head + i) % SP_EXEC_Q_MAX;
        if (slot >= 0 && s_exec_q[idx].slot == slot) {
            continue;
        }
        kept[n++] = s_exec_q[idx];
    }
    s_exec_q_head = 0;
    s_exec_q_tail = n % SP_EXEC_Q_MAX;
    s_exec_q_count = n;
    for (i = 0; i < n; ++i) {
        s_exec_q[i] = kept[i];
    }
}

static int exec_queue_push(int slot, uint32_t handle, const char *json, uint32_t len,
                           const char *msg, int is_new_doc, int is_new_alloc,
                           int needs_inspect)
{
    SpPendingExec *e;
    if (s_exec_q_count >= SP_EXEC_Q_MAX || len == 0u || len >= sizeof(e->json)) {
        return 0;
    }
    e = &s_exec_q[s_exec_q_tail];
    e->slot = slot;
    e->handle = handle;
    e->len = len;
    memcpy(e->json, json, len);
    e->json[len] = '\0';
    snprintf(e->msg, sizeof(e->msg), "%s", msg ? msg : "");
    e->is_new_doc = is_new_doc;
    e->is_new_alloc = is_new_alloc;
    e->needs_inspect = needs_inspect;
    s_exec_q_tail = (s_exec_q_tail + 1) % SP_EXEC_Q_MAX;
    s_exec_q_count++;
    return 1;
}

static int exec_queue_pop(SpPendingExec *out)
{
    if (s_exec_q_count <= 0) return 0;
    if (out) *out = s_exec_q[s_exec_q_head];
    s_exec_q_head = (s_exec_q_head + 1) % SP_EXEC_Q_MAX;
    s_exec_q_count--;
    return 1;
}

static void clear_pending_submit_flags(int close_new_alloc)
{
    if (close_new_alloc) {
        int i;
        if (s_pending_new_doc_allocated && s_pending_new_doc_slot >= 0) {
            sp_shell_close_doc_slot_mac((uint32_t)s_pending_new_doc_slot);
        }
        for (i = 0; i < s_exec_q_count; ++i) {
            int idx = (s_exec_q_head + i) % SP_EXEC_Q_MAX;
            SpPendingExec *e = &s_exec_q[idx];
            if (e->is_new_doc && e->is_new_alloc && e->slot >= 0) {
                e->is_new_alloc = 0;
                sp_shell_close_doc_slot_mac((uint32_t)e->slot);
            }
        }
    }
    s_pending_new_doc_name = 0;
    s_pending_new_doc_slot = -1;
    s_pending_new_doc_allocated = 0;
    s_active_edit_needs_inspect = 0;
    s_pending_inspect_refresh = 0;
    s_pending_inspect_slot = -1;
    s_pending_inspect_handle = 0u;
    s_deferred_inspect_tick = 0u;
    s_deferred_inspect_slot = -1;
    s_deferred_inspect_handle = 0u;
    s_pending_blit_valid = 0;
    s_pending_blit_full = 0;
    s_pending_blit_handle = 0u;
    s_pending_sel_refresh = 0;
    s_pending_preview_clear = 0;
    s_pending_color_sample = 0;
    s_pending_preview_slot = -1;
    s_pending_preview_handle = 0u;
    s_pending_promote_refresh = 0;
    s_pending_promote_slot = -1;
    s_pending_promote_handle = 0u;
    if (s_pending_action_op == 1) {
        s_actions.recording = 0;
        s_action_ui.recording = 0u;
        sp_layers_ui_refresh_mac();
    }
    s_pending_action_op = 0;
    s_pending_action_slot = -1;
    s_pending_action_handle = 0u;
    s_pending_path_overlay = 0;
    s_pending_add_adj_kind = -1;
    s_pending_add_adj_slot = -1;
    s_pending_add_adj_handle = 0u;
    s_exec_q_head = 0;
    s_exec_q_tail = 0;
    s_exec_q_count = 0;
    s_clear_ink_on_tile_idle = 0;
    s_clear_ink_slot = -1;
}

static int invalidate_all_engine_handles(void)
{
    uint32_t i;
    int had_engine_doc = 0;
    for (i = 0; i < SP_DOCWIN_MAX_DOCS; ++i) {
        SpDocWindow *d = sp_shell_doc_slot_mac(i);
        if (d) {
            if (d->is_engine_doc) had_engine_doc = 1;
            d->is_engine_doc = 0;
            d->engine_handle = 0u;
            d->engine_rev = 0u;
            d->crop.active = 0;
            d->sel_outline.has_selection = 0;
            d->sel_outline.seg_count = 0;
            d->surface_gen = 0u;
            d->surface_w = 0;
            d->surface_h = 0;
            d->surface_dirty = 0;
            d->surface_fail_w = 0;
            d->surface_fail_h = 0;
            d->use_surface = 0;
            sp_docwin_reset_tiles(d);
        }
        s_doc_states[i].has_selection = 0;
        s_doc_states[i].has_preview = 0;
        if (s_doc_states[i].pending_op != SP_PEND_NONE) {
            (void)sp_state_finish_pending(&s_doc_states[i], s_doc_states[i].pending_req_id,
                                          s_doc_states[i].doc_rev, 0);
        }
    }
    s_close_q_head = 0;
    s_close_q_tail = 0;
    s_tile_doc_slot = -1;
    s_tile_doc_handle = 0u;
    s_pending_op_valid = 0;
    s_pending_op_slot = -1;
    s_pending_op_doc_handle = 0u;
    s_pending_hist_for_modal = 0;
    s_stale_rev_retries = 0;
    s_overlay_dirty = 0;
    s_overlay_req_handle = 0u;
    s_overlay_done_handle = 0u;
    s_overlay_done_rev = 0u;
    s_tx_has_base = 0;
    s_overlay_tx_preview_pending = 0;
    clear_pending_submit_flags(0);
    return had_engine_doc;
}

static int submit_op_for_slot(int slot, uint32_t op, const char *req_data, uint32_t req_len,
                              const char *busy_msg, int lock_ui)
{
    SpAppState *dst = NULL;
    SpDocWindow *dw = (slot >= 0) ? resolve_live_slot(slot, 0u, &dst) : sp_shell_active_doc_mac();
    uint32_t req_id = 0;
    uint32_t handle = (dw && dw->is_engine_doc) ? dw->engine_handle : 0u;
    uint32_t rev = (dw && dw->is_engine_doc) ? dw->engine_rev : 0u;
    if (!dst) dst = &s_state;
    if (!s_hybrid_online || !s_hybrid.open_ok) {
        if (busy_msg) sp_state_set_status(dst, "Engine offline; local state preserved.");
        return 0;
    }
    if (s_engine_phase != SP_EP_READY) {
        if (busy_msg) {
            char bmsg[SP_STATUS_MAX];
            snprintf(bmsg, sizeof(bmsg), "Busy (phase=%d)...", (int)s_engine_phase);
            sp_state_set_status(dst, bmsg);
            if (dw) sp_docwin_inval_status_mac(dw);
        }
        return 0;
    }
    if (handle != 0u && s_deferred_inspect_tick != 0u &&
        s_deferred_inspect_handle == handle) {
        s_deferred_inspect_tick = 0u;
        s_deferred_inspect_slot = -1;
        s_deferred_inspect_handle = 0u;
    }
    if (op != SP_OP_SCHEMA && !(op == SP_OP_EXEC && handle == 0) && handle == 0) return 0;

    if (req_len > sizeof(s_hybrid.chunk_buf)) {
        if (busy_msg) {
            sp_state_set_status_notice(dst, "Request too large for engine buffer.", 180u);
            if (dw) sp_docwin_inval_status_mac(dw);
        }
        return 0;
    }
    if (dw && op != SP_OP_SELECTION_OUTLINE &&
        op != SP_OP_THUMBNAIL && op != SP_OP_OVERLAY &&
        (!s_ui_ops_ok || (op != (uint32_t)s_ui_ops.thumbnail &&
                          op != (uint32_t)s_ui_ops.overlay))) {
        /* Clear stale pre-edit tile requests and bump generation so late tiles discard. */
        bump_and_clear_inflight(dw, dst);
    }
    if (req_len > 0) {
        memcpy(s_hybrid.chunk_buf, req_data, req_len);
    }
    if (!SheepHybridSubmit(&s_hybrid, SheepHybridMacTransport(), handle, rev, op,
                           (req_len > 0) ? (uint32_t)(uintptr_t)s_hybrid.chunk_buf : 0u,
                           req_len, &req_id)) {
        char emsg[SP_STATUS_MAX];
        snprintf(emsg, sizeof(emsg), "Engine submit failed (%s); local state preserved.",
                 SheepHybridErrorName(s_hybrid.last_err_code));
        sp_state_set_status(dst, emsg);
        if (dw) sp_docwin_inval_status_mac(dw);
        return 0;
    }
    s_active_req_id = req_id;
    s_active_edit_op = op;
    s_active_edit_ui_rev = dst->doc_rev;
    if (op == SP_OP_EXEC) {
        s_active_edit_needs_inspect = sp_exec_json_needs_inspect(req_data, (size_t)req_len);
    } else if (op == SP_OP_APPLY_STROKE || op == SP_OP_UNDO || op == SP_OP_REDO ||
               op == SP_OP_SET_LAYER_OPACITY || op == SP_OP_SET_LAYER_VISIBLE) {
        s_active_edit_needs_inspect = 1;
    } else {
        s_active_edit_needs_inspect = 0;
    }
    s_active_doc_slot_req = (slot >= 0) ? slot : sp_shell_active_doc_idx_mac();
    s_active_doc_handle_req = handle;
    s_engine_phase = (op == SP_OP_SELECTION_OUTLINE) ? SP_EP_SEL_OUTLINE_WAIT : SP_EP_SUBMIT_WAIT;
    s_phase_start_ticks = TickCount();
    if (lock_ui) {
        sp_state_begin_pending(dst, SP_PEND_SUBMIT, req_id, dst->doc_rev, 0);
    }
    if (busy_msg) sp_state_set_status(dst, busy_msg);
    return 1;
}

static void submit_op(uint32_t op, const char *req_data, uint32_t req_len,
                      const char *busy_msg, int lock_ui)
{
    (void)submit_op_for_slot(sp_shell_active_doc_idx_mac(), op, req_data, req_len, busy_msg, lock_ui);
}

static int submit_exec_json_or_queue(const char *json, uint32_t len, const char *busy_msg,
                                     int queue_if_busy)
{
    int aidx = sp_shell_active_doc_idx_mac();
    SpDocWindow *dw = (aidx >= 0) ? resolve_live_slot(aidx, 0u, NULL) : NULL;
    uint32_t handle = (dw && dw->is_engine_doc) ? dw->engine_handle : 0u;
    int needs_inspect = sp_exec_json_needs_inspect(json, (size_t)len);
    if (s_engine_phase != SP_EP_READY) {
        if (queue_if_busy) {
            if (exec_queue_push(aidx, handle, json, len, busy_msg,
                                s_pending_new_doc_name,
                                s_pending_new_doc_allocated,
                                needs_inspect)) {
                s_pending_new_doc_name = 0;
                s_pending_new_doc_slot = -1;
                s_pending_new_doc_allocated = 0;
                /* Cancel any queued preview.clear only for this exact doc slot/handle. */
                if (needs_inspect && s_pending_preview_clear &&
                    s_pending_preview_slot == aidx && s_pending_preview_handle == handle) {
                    s_pending_preview_clear = 0;
                    s_pending_preview_slot = -1;
                    s_pending_preview_handle = 0u;
                }
                return 1;
            }
            {
                SpAppState *dst = (aidx >= 0 && aidx < (int)SP_DOCWIN_MAX_DOCS) ? &s_doc_states[aidx] : &s_state;
                sp_state_set_status(dst, "Engine busy queue full; try again.");
                if (dw) sp_docwin_inval_status_mac(dw);
            }
        }
        return 0;
    }
    return submit_op_for_slot(aidx, SP_OP_EXEC, json, len, busy_msg, s_in_preview_modal ? 0 : 1);
}

static int submit_exec_json(const char *json, uint32_t len, const char *busy_msg)
{
    return submit_exec_json_or_queue(json, len, busy_msg, !s_in_preview_modal);
}

static int submit_simple_exec(const char *cmd_id, const char *params_json, const char *busy_msg)
{
    int n = snprintf(s_req_json, sizeof(s_req_json),
                     "{\"cmd\":\"%s\",\"params\":%s}",
                     cmd_id, params_json ? params_json : "{}");
    if (n > 0 && (size_t)n < sizeof(s_req_json)) {
        snprintf(s_last_exec_cmd, sizeof(s_last_exec_cmd), "%s", cmd_id);
        return submit_exec_json(s_req_json, (uint32_t)n, busy_msg);
    }
    return 0;
}

/* Speedup #4: send view.setScale matching zoom level. */
static void send_view_scale(SpDocWindow *dw)
{
    uint32_t num = 1, den = 1;
    char pbuf[64];
    char nbuf[24], dbuf[24];
    if (!dw || !dw->is_engine_doc || s_engine_phase != SP_EP_READY) return;
    sp_docwin_view_scale(dw->zoom_pct, &num, &den);
    if (num == dw->scale_num && den == dw->scale_den) return;
    dw->scale_num = num;
    dw->scale_den = den;
    s_state.view_scale_num = num;
    s_state.view_scale_den = den;
    sp_fmt_u64(nbuf, num);
    sp_fmt_u64(dbuf, den);
    snprintf(pbuf, sizeof(pbuf), "{\"num\":%s,\"den\":%s}", nbuf, dbuf);
    submit_simple_exec("view.setScale", pbuf, NULL);
}

static void request_selection_outline_for_slot(int slot, uint32_t expected_handle)
{
    SpAppState *dst = NULL;
    SpDocWindow *dw = resolve_live_slot(slot, expected_handle, &dst);
    if (!dw || !dst || !dw->is_engine_doc || s_engine_phase != SP_EP_READY) return;
    if (!dst->has_selection) {
        dw->sel_outline.has_selection = 0;
        dw->sel_outline.seg_count = 0;
        return;
    }
    submit_op_for_slot(slot, SP_OP_SELECTION_OUTLINE, "{}", 2, NULL, 0);
}

static void request_selection_outline(void)
{
    int aidx = sp_shell_active_doc_idx_mac();
    SpDocWindow *dw = (aidx >= 0) ? resolve_live_slot(aidx, 0u, NULL) : NULL;
    if (dw) request_selection_outline_for_slot(aidx, dw->engine_handle);
}

static void start_schema_fetch(uint32_t offset)
{
    int len;
    uint32_t req_id = 0;
    s_schema_offset = offset;
    len = sp_schema_fmt_page_req(s_req_json, sizeof(s_req_json), offset, SP_SCHEMA_PAGE_LIMIT);
    if (len <= 0) {
        s_engine_phase = SP_EP_READY;
        return;
    }
    memcpy(s_hybrid.chunk_buf, s_req_json, (size_t)len);
    if (!SheepHybridSubmit(&s_hybrid, SheepHybridMacTransport(), 0u, 0u, SP_OP_SCHEMA,
                           (uint32_t)(uintptr_t)s_hybrid.chunk_buf, (uint32_t)len, &req_id)) {
        s_engine_phase = SP_EP_READY;
        return;
    }
    s_active_req_id = req_id;
    s_engine_phase = SP_EP_SCHEMA_WAIT;
    s_phase_start_ticks = TickCount();
}

static void start_hybrid_connect_ex(int keep_open_file)
{
    int had_docs;
    if (s_engine_phase == SP_EP_OPENING || s_engine_phase == SP_EP_CAPS_WAIT) return;
    if (!keep_open_file) close_open_file();
    s_deferred_op = SP_DEF_NONE;
    had_docs = invalidate_all_engine_handles();
    s_reconnected_with_docs = had_docs;
    if (s_hybrid_online) {
        SheepHybridClose(&s_hybrid, SheepHybridMacTransport());
        s_hybrid_online = 0;
    }
    s_caps_ok = 0;
    memset(&s_caps, 0, sizeof(s_caps));
    if (!SheepHybridDiscover(&s_hybrid, SheepHybridMacTransport(), SH_CAPS_V11)) {
        if (keep_open_file) close_open_file();
        s_engine_phase = SP_EP_OFFLINE;
        if (s_hybrid.hello.ok &&
            s_hybrid.hello.major == SH_PROTO_MAJOR &&
            (s_hybrid.proto_minor < SH_PROTO_V11_MINOR ||
             (s_hybrid.hello.caps_or_err & SH_CAP_SHM_SURFACE) == 0u)) {
            sp_state_set_status(&s_state,
                                "SheepPhoto requires Hybrid 1.1 runtime (surface support).");
        } else {
            sp_state_set_status(&s_state, "Local preview mode (no SheepHybrid 1.1 host).");
        }
        sp_shell_refresh_all_mac();
        return;
    }
    if (s_hybrid.proto_minor < SH_PROTO_V11_MINOR ||
        (s_hybrid.hello.caps_or_err & SH_CAP_SHM_SURFACE) == 0u) {
        if (keep_open_file) close_open_file();
        s_engine_phase = SP_EP_OFFLINE;
        sp_state_set_status(&s_state,
                            "SheepPhoto requires Hybrid 1.1 runtime (surface support).");
        sp_shell_refresh_all_mac();
        return;
    }
    s_hybrid_online = 1;
    if (!SheepHybridOpen(&s_hybrid, SheepHybridMacTransport(),
                         SH_FEAT_VIEWPORT_TILES | SH_FEAT_STREAMS | SH_FEAT_SURFACE)) {
        char emsg[SP_STATUS_MAX];
        if (keep_open_file) close_open_file();
        format_hybrid_err(emsg, sizeof(emsg), "SheepHybrid open failed", s_hybrid.last_err_code);
        s_engine_phase = SP_EP_OFFLINE;
        sp_state_set_status(&s_state, emsg);
        sp_shell_refresh_all_mac();
        return;
    }
    s_engine_phase = SP_EP_OPENING;
    s_phase_start_ticks = TickCount();
    sp_state_set_status(&s_state, "Connecting to SheepHybrid 1.1 engine...");
    sp_shell_refresh_all_mac();
}

/* --- Cooperative preview modal callbacks for sp_dialog.c --- */

static unsigned step_engine_idle(void *user);

static void dlg_preview_set_cb(void *user, const char *pjson, uint32_t len)
{
    (void)user;
    if (!pjson || len == 0 || s_engine_phase != SP_EP_READY) return;
    s_in_preview_modal = 1;
    submit_exec_json(pjson, len, NULL);
    s_in_preview_modal = 0;
}

static void dlg_preview_clear_cb(void *user)
{
    int aidx = sp_shell_active_doc_idx_mac();
    SpDocWindow *dw = (aidx >= 0) ? resolve_live_slot(aidx, 0u, NULL) : NULL;
    (void)user;
    if (s_engine_phase == SP_EP_READY) {
        s_in_preview_modal = 1;
        submit_simple_exec("preview.clear", "{}", NULL);
        s_in_preview_modal = 0;
        s_pending_preview_clear = 0;
        s_pending_preview_slot = -1;
        s_pending_preview_handle = 0;
    } else if (dw && dw->is_engine_doc) {
        /* Queue clear bound to this exact doc slot/handle so Cancel never leaves a stale preview. */
        s_pending_preview_clear = 1;
        s_pending_preview_slot = aidx;
        s_pending_preview_handle = dw->engine_handle;
    }
}

static void modal_req_histogram_cb(void *user)
{
    (void)user;
    if (s_engine_phase == SP_EP_READY) {
        s_in_preview_modal = 1;
        submit_simple_exec("document.histogram", "{}", NULL);
        s_in_preview_modal = 0;
    }
}

static int dlg_pick_color_cb(void *user, const char *prompt, uint8_t io_rgba[4])
{
    (void)user;
    sp_tools_ui_pick_color_mac(&s_state, prompt, io_rgba);
    return 1;
}

static unsigned dlg_cooperative_idle_cb(void *user)
{
    unsigned delay;
    s_in_preview_modal = 1;
    delay = step_engine_idle(user);
    s_in_preview_modal = 0;
    return delay;
}

static void dlg_on_update_cb(void *user, WindowPtr win)
{
    (void)user;
    sp_shell_handle_update_mac(win);
}

static const SpDialogCallbacks kDlgCallbacks = {
    NULL,
    dlg_preview_set_cb,
    dlg_preview_clear_cb,
    dlg_cooperative_idle_cb,
    dlg_on_update_cb,
    dlg_pick_color_cb
};

static const SpLevelsCallbacks kLevelsCallbacks = {
    NULL,
    modal_req_histogram_cb,
    dlg_preview_set_cb,
    dlg_preview_clear_cb,
    dlg_cooperative_idle_cb,
    dlg_on_update_cb
};

static const SpCurvesCallbacks kCurvesCallbacks = {
    NULL,
    modal_req_histogram_cb,
    dlg_preview_set_cb,
    dlg_preview_clear_cb,
    dlg_cooperative_idle_cb,
    dlg_on_update_cb
};

static const SpHueSatCallbacks kHueSatCallbacks = {
    NULL,
    dlg_preview_set_cb,
    dlg_preview_clear_cb,
    dlg_cooperative_idle_cb,
    dlg_on_update_cb
};

static const SpColorBalCallbacks kColorBalCallbacks = {
    NULL,
    dlg_preview_set_cb,
    dlg_preview_clear_cb,
    dlg_cooperative_idle_cb,
    dlg_on_update_cb
};

static const SpCanvasSizeCallbacks kCanvasSizeCallbacks = {
    NULL,
    dlg_cooperative_idle_cb,
    dlg_on_update_cb
};

static const SpGalleryCallbacks kGalleryCallbacks = {
    NULL,
    dlg_preview_set_cb,
    dlg_preview_clear_cb,
    dlg_cooperative_idle_cb,
    dlg_on_update_cb
};

static SpNewDocModel       s_nd_model;
static SpImageSizeModel    s_is_model;
static SpExportModel       s_ex_model;
static SpFillStrokeModel   s_fs_model;
static SpLayerEffectsModel s_fx_model;
static SpLiquifyModel      s_liq_model;
static char                s_studio_json[8192];

static int                 s_studio_op_err = 0;

static int promote_startup_placeholder_to_engine_doc(void)
{
    SpDocWindow *dw = sp_shell_active_doc_mac();
    int n;
    if (!dw || dw->is_engine_doc || s_state.dirty) {
        return 0;
    }
    if (!s_hybrid_online || !s_hybrid.open_ok || s_engine_phase != SP_EP_READY) {
        return 0;
    }
    sp_studios_newdoc_init(&s_nd_model);
    sp_studios_newdoc_apply_preset(&s_nd_model, SP_NEWDOC_PRESET_512);
    snprintf(s_nd_model.name, sizeof(s_nd_model.name), "Untitled");
    s_pending_new_doc_slot = sp_shell_active_doc_idx_mac();
    s_pending_new_doc_name = 1;
    s_pending_new_doc_allocated = 0;
    n = sp_studios_fmt_new_doc(&s_nd_model, s_studio_json, sizeof(s_studio_json));
    if (n <= 0 || !submit_exec_json(s_studio_json, (uint32_t)n, "Creating document...")) {
        s_pending_new_doc_name = 0;
        s_pending_new_doc_slot = -1;
        s_pending_new_doc_allocated = 0;
        return 0;
    }
    return 1;
}

static int studios_wait_idle_cb(void *user, unsigned timeout_ticks)
{
    uint32_t t0 = (uint32_t)TickCount();
    (void)user;
    s_studio_op_err = 0;
    s_in_preview_modal = 1;
    while (s_engine_phase != SP_EP_READY) {
        if (!s_hybrid_online || !s_hybrid.open_ok || s_engine_phase == SP_EP_OFFLINE) {
            s_in_preview_modal = 0;
            return 0;
        }
        if ((uint32_t)((uint32_t)TickCount() - t0) >= timeout_ticks) {
            s_in_preview_modal = 0;
            return 0;
        }
        (void)step_engine_idle(NULL);
    }
    s_in_preview_modal = 0;
    return s_studio_op_err ? 0 : 1;
}

static int studios_undo_cb(void *user)
{
    int aidx = sp_shell_active_doc_idx_mac();
    int ok;
    (void)user;
    if (!s_hybrid_online || !s_hybrid.open_ok || s_engine_phase == SP_EP_OFFLINE) return 0;
    if (s_engine_phase != SP_EP_READY) {
        if (!studios_wait_idle_cb(NULL, 300u)) return 0;
    }
    s_in_preview_modal = 1;
    ok = submit_op_for_slot(aidx, SP_OP_UNDO, NULL, 0u, NULL, 0);
    s_in_preview_modal = 0;
    if (!ok) return 0;
    return studios_wait_idle_cb(NULL, 300u);
}

static int studios_exec_cb(void *user, const char *json, uint32_t len, const char *msg)
{
    int aidx = sp_shell_active_doc_idx_mac();
    int ok;
    (void)user;
    if (!json || len == 0u || !s_hybrid_online || !s_hybrid.open_ok) return 0;
    if (s_engine_phase != SP_EP_READY) {
        if (!studios_wait_idle_cb(NULL, 300u)) return 0;
    }
    s_in_preview_modal = 1;
    ok = submit_op_for_slot(aidx, SP_OP_EXEC, json, len, msg, 0);
    s_in_preview_modal = 0;
    return ok;
}

static int studios_fetch_thumb_cb(void *user, GWorldPtr *io_gw, int *io_w, int *io_h)
{
    int aidx = sp_shell_active_doc_idx_mac();
    SpDocWindow *dw = (aidx >= 0) ? resolve_live_slot(aidx, 0u, NULL) : NULL;
    uint32_t thumb_op = (s_ui_ops_ok && s_ui_ops.thumbnail != 0u)
                            ? (uint32_t)s_ui_ops.thumbnail
                            : (uint32_t)SP_OP_THUMBNAIL;
    int n;
    (void)user;
    if (!dw || !dw->is_engine_doc || dw->engine_handle == 0u) return 0;
    if (s_engine_phase != SP_EP_READY) {
        if (!studios_wait_idle_cb(NULL, 300u)) return 0;
    }
    n = snprintf(s_req_json, sizeof(s_req_json), "{\"target\":\"doc\",\"max_dim\":64}");
    if (n <= 0) return 0;
    s_in_preview_modal = 1;
    if (!submit_op_for_slot(aidx, thumb_op, s_req_json, (uint32_t)n, NULL, 0)) {
        s_in_preview_modal = 0;
        return 0;
    }
    s_engine_phase = SP_EP_THUMB_WAIT;
    s_thumb_req_kind = 1;
    s_thumb_req_lid = 0u;
    s_thumb_req_rev = s_state.doc_rev;
    s_thumb_req_handle = dw->engine_handle;
    if (!studios_wait_idle_cb(NULL, 300u)) {
        s_in_preview_modal = 0;
        return 0;
    }
    s_in_preview_modal = 0;
    if (s_minimap_gw && s_minimap_w > 0 && s_minimap_h > 0 &&
        s_minimap_done_handle == dw->engine_handle) {
        if (io_gw) *io_gw = s_minimap_gw;
        if (io_w) *io_w = s_minimap_w;
        if (io_h) *io_h = s_minimap_h;
        return 1;
    }
    return 0;
}

static const SpStudiosCallbacks kStudiosCallbacks = {
    NULL,
    dlg_on_update_cb,
    dlg_cooperative_idle_cb,
    dlg_pick_color_cb,
    studios_exec_cb,
    studios_wait_idle_cb,
    studios_undo_cb,
    studios_fetch_thumb_cb
};

static int open_levels_dialog(void)
{
    SpLevelsModel lm;
    char exec_buf[768];
    int len;
    sp_levels_init(&lm);
    s_pending_hist_for_modal = 1;
    if (sp_levels_run_modal(&lm, &s_state, &kLevelsCallbacks)) {
        s_pending_hist_for_modal = 0;
        len = sp_levels_encode_exec_json(&lm, exec_buf, sizeof(exec_buf));
        if (len > 0) {
            submit_exec_json(exec_buf, (uint32_t)len, "Levels...");
            sp_shell_refresh_all_mac();
            return 1;
        }
    }
    s_pending_hist_for_modal = 0;
    sp_shell_refresh_all_mac();
    return 0;
}

static int open_curves_dialog(void)
{
    SpCurvesModel cm;
    char exec_buf[1152];
    int len;
    sp_curves_init(&cm);
    s_pending_hist_for_modal = 2;
    if (sp_curves_run_modal(&cm, &s_state, &kCurvesCallbacks)) {
        s_pending_hist_for_modal = 0;
        len = sp_curves_encode_exec_json(&cm, exec_buf, sizeof(exec_buf));
        if (len > 0) {
            submit_exec_json(exec_buf, (uint32_t)len, "Curves...");
            sp_shell_refresh_all_mac();
            return 1;
        }
    }
    s_pending_hist_for_modal = 0;
    sp_shell_refresh_all_mac();
    return 0;
}

static int open_huesat_dialog(void)
{
    SpHueSatModel hm;
    char exec_buf[1024];
    int len;
    sp_huesat_init(&hm);
    if (sp_huesat_run_modal(&hm, &s_state, &kHueSatCallbacks)) {
        len = sp_huesat_encode_exec_json(&hm, exec_buf, sizeof(exec_buf));
        if (len > 0) {
            submit_exec_json(exec_buf, (uint32_t)len, "Hue/Saturation...");
            sp_shell_refresh_all_mac();
            return 1;
        }
    }
    sp_shell_refresh_all_mac();
    return 0;
}

static int open_colorbal_dialog(void)
{
    SpColorBalModel cm;
    char exec_buf[768];
    int len;
    sp_colorbal_init(&cm);
    if (sp_colorbal_run_modal(&cm, &s_state, &kColorBalCallbacks)) {
        len = sp_colorbal_encode_exec_json(&cm, exec_buf, sizeof(exec_buf));
        if (len > 0) {
            submit_exec_json(exec_buf, (uint32_t)len, "Color Balance...");
            sp_shell_refresh_all_mac();
            return 1;
        }
    }
    sp_shell_refresh_all_mac();
    return 0;
}

static int open_canvassize_dialog(void)
{
    SpCanvasSizeModel cm;
    char exec_buf[256];
    int len;
    sp_canvassize_init(&cm, (int)s_state.doc_w, (int)s_state.doc_h);
    if (sp_canvassize_run_modal(&cm, &s_state, &kCanvasSizeCallbacks)) {
        len = sp_canvassize_encode_exec_json(&cm, exec_buf, sizeof(exec_buf));
        if (len > 0) {
            submit_exec_json(exec_buf, (uint32_t)len, "Canvas Size...");
            if (s_state.has_selection) s_pending_sel_refresh = 1;
            sp_shell_refresh_all_mac();
            return 1;
        }
    }
    sp_shell_refresh_all_mac();
    return 0;
}

static int open_filter_gallery_dialog(void)
{
    SpGalleryModel gm;
    const char *init_id = NULL;
    char exec_buf[1664];
    int len;
    if (s_last_filter_idx >= 0 && (uint32_t)s_last_filter_idx < s_schema.cmd_count &&
        s_schema.cmds[s_last_filter_idx].category == SP_CAT_GALLERY) {
        init_id = s_schema.cmds[s_last_filter_idx].id;
    }
    if (!sp_gallery_init(&gm, &s_schema, init_id)) {
        sp_state_set_status(&s_state, "Filter Gallery unavailable.");
        sp_shell_refresh_all_mac();
        return 0;
    }
    if (sp_gallery_run_modal(&gm, &s_state, &kGalleryCallbacks)) {
        len = sp_gallery_encode_exec_json(&gm, exec_buf, sizeof(exec_buf));
        if (len > 0) {
            int cidx = sp_gallery_cmd_index(&gm, gm.selected_list_idx);
            if (cidx >= 0) s_last_filter_idx = cidx;
            submit_exec_json(exec_buf, (uint32_t)len,
                             gm.dlg.cmd ? gm.dlg.cmd->label : "Filter Gallery...");
            sp_shell_refresh_all_mac();
            return 1;
        }
    }
    sp_shell_refresh_all_mac();
    return 0;
}

static int open_text_dialog(int is_edit, float doc_x, float doc_y)
{
    SpTextDlgModel tm;
    uint64_t lid = 0;
    char exec_buf[1024];
    int len;
    if (is_edit && s_state.selected_layer < s_state.layer_count) {
        lid = s_state.layers[s_state.selected_layer].id;
    }
    sp_text_dlg_init(&tm, is_edit, lid, doc_x, doc_y, s_state.fg_rgba);
    if (!is_edit) {
        tm.size_pt = (s_state.type_size >= 8 && s_state.type_size <= 200) ? s_state.type_size : 24;
        tm.weight = (s_state.type_weight >= 400 && s_state.type_weight <= 700) ? s_state.type_weight : 400;
        tm.align = (s_state.type_align >= 0 && s_state.type_align <= 2) ? s_state.type_align : 0;
    }
    if (sp_text_dlg_run_modal(&tm, &s_state, &kDlgCallbacks)) {
        len = sp_text_dlg_encode_exec_json(&tm, exec_buf, sizeof(exec_buf));
        if (len > 0) {
            submit_exec_json(exec_buf, (uint32_t)len, is_edit ? "Editing text..." : "Adding text...");
            sp_shell_refresh_all_mac();
            return 1;
        }
    }
    sp_shell_refresh_all_mac();
    return 0;
}

static int open_schema_dialog(int schema_idx)
{
    SpDialogModel dm;
    char exec_buf[1664];
    int len;
    int accepted = 0;
    if (schema_idx < 0 || (uint32_t)schema_idx >= s_schema.cmd_count) return 0;
    /* Intercept Levels, Curves, Hue/Saturation, Color Balance, and Canvas Size with dedicated Classic QuickDraw dialogs. */
    if (strcmp(s_schema.cmds[schema_idx].id, "image.adjustments.levels") == 0) {
        return open_levels_dialog();
    }
    if (strcmp(s_schema.cmds[schema_idx].id, "image.adjustments.curves") == 0) {
        return open_curves_dialog();
    }
    if (strcmp(s_schema.cmds[schema_idx].id, "image.adjustments.hueSaturation") == 0) {
        return open_huesat_dialog();
    }
    if (strcmp(s_schema.cmds[schema_idx].id, "image.adjustments.colorBalance") == 0) {
        return open_colorbal_dialog();
    }
    if (strcmp(s_schema.cmds[schema_idx].id, "document.canvasSize") == 0) {
        return open_canvassize_dialog();
    }
    if (!sp_dialog_model_init(&dm, &s_schema, &s_schema.cmds[schema_idx],
                              qd.screenBits.bounds.right, qd.screenBits.bounds.bottom)) {
        return 0;
    }
    if (sp_dialog_run_modal(&dm, &s_state, &kDlgCallbacks)) {
        len = sp_dialog_encode_exec_json(&dm, exec_buf, sizeof(exec_buf), NULL);
        if (len > 0) {
            if (s_schema.cmds[schema_idx].category == SP_CAT_FILTER ||
                s_schema.cmds[schema_idx].category == SP_CAT_GALLERY) {
                s_last_filter_idx = schema_idx;
            }
            submit_exec_json(exec_buf, (uint32_t)len, s_schema.cmds[schema_idx].label);
            accepted = 1;
        }
    }
    sp_shell_refresh_all_mac();
    return accepted;
}

/* --- Open / Import & Atomic Save Copy / Export --- */

static void begin_open_stream(void)
{
    SpAppState *ost = NULL;
    SpDocWindow *dw = resolve_live_slot(s_open_doc_slot, 0u, &ost);
    if (s_open_ref == 0 || !dw || !ost) {
        close_open_file();
        if (s_open_allocated_slot && s_open_doc_slot >= 0) {
            sp_shell_close_doc_slot_mac((uint32_t)s_open_doc_slot);
        }
        s_open_doc_slot = -1;
        s_open_allocated_slot = 0;
        return;
    }
    if (dw) dw->tile_q_head = dw->tile_q_tail;
    if (SheepHybridStreamUploadBegin(&s_stream, &s_hybrid, SheepHybridMacTransport(),
                                     0u, s_open_kind, s_open_eof, NULL, 0u) != SH_STREAM_RC_OK) {
        close_open_file();
        if (s_open_allocated_slot && s_open_doc_slot >= 0) {
            sp_shell_close_doc_slot_mac((uint32_t)s_open_doc_slot);
        }
        s_open_doc_slot = -1;
        s_open_allocated_slot = 0;
        s_engine_phase = s_hybrid.open_ok ? SP_EP_READY : SP_EP_OFFLINE;
        sp_state_set_status(&s_state, "Engine refused Open/Import stream.");
        sp_shell_refresh_all_mac();
        return;
    }
    s_engine_phase = SP_EP_OPEN_UPLOAD;
    s_phase_start_ticks = TickCount();
    sp_state_begin_pending(ost, SP_PEND_OPEN_STREAM, s_stream.stream_id,
                           ost->doc_rev, (uint64_t)s_open_eof);
    sp_state_set_status(ost, "Importing file to engine...");
    sp_shell_refresh_all_mac();
}

static void begin_save_stream(void)
{
    SpAppState *sst = NULL;
    SpDocWindow *dw;
    uint32_t handle;
    if (s_save_doc_slot < 0) {
        s_save_doc_slot = sp_shell_active_doc_idx_mac();
        dw = (s_save_doc_slot >= 0) ? resolve_live_slot(s_save_doc_slot, 0u, &sst) : NULL;
        s_save_doc_handle = (dw && dw->is_engine_doc) ? dw->engine_handle : 0u;
        s_save_rev = sst ? sst->doc_rev : s_state.doc_rev;
    } else {
        dw = resolve_live_slot(s_save_doc_slot, s_save_doc_handle, &sst);
    }
    if (!dw || !sst || !dw->is_engine_doc || dw->engine_handle == 0u) {
        s_save_doc_slot = -1;
        s_save_doc_handle = 0u;
        s_engine_phase = s_hybrid.open_ok ? SP_EP_READY : SP_EP_OFFLINE;
        sp_state_set_status(&s_state, "Save canceled: document closed.");
        sp_shell_refresh_all_mac();
        return;
    }
    handle = dw->engine_handle;
    dw->tile_q_head = dw->tile_q_tail;
    s_save_offset = 0;
    s_save_total = 0;
    s_save_grant_pending = 0;
    s_save_tx_started = 0;
    memset(&s_save_tx, 0, sizeof(s_save_tx));

    if (SheepHybridStreamDownloadBegin(&s_stream, &s_hybrid, SheepHybridMacTransport(),
                                       handle, s_save_kind,
                                       (s_save_meta_len > 0) ? (const uint8_t *)s_save_meta : NULL,
                                       s_save_meta_len) != SH_STREAM_RC_OK) {
        s_save_doc_slot = -1;
        s_save_doc_handle = 0u;
        s_engine_phase = s_hybrid.open_ok ? SP_EP_READY : SP_EP_OFFLINE;
        sp_state_set_status(sst, "Engine refused save/export stream.");
        sp_shell_refresh_all_mac();
        return;
    }
    s_engine_phase = SP_EP_SAVE_WAIT_CREDIT;
    s_phase_start_ticks = TickCount();
    sp_state_begin_pending(sst, SP_PEND_SAVE_STREAM, s_stream.stream_id, s_save_rev, 0);
    sp_state_set_status(sst, "Preparing Save/Export stream...");
    sp_shell_refresh_all_mac();
}

static int may_close_doc(void *user, uint32_t slot_idx, int interactive)
{
    SpAppState *dst;
    int choice;
    (void)user;
    if (slot_idx >= SP_DOCWIN_MAX_DOCS) return 1;
    dst = &s_doc_states[slot_idx];
    if (!dst->dirty) { dst->closing = 1; return 1; }
    if (!interactive) return 0;
    sp_state_modal_enter(dst);
    choice = LabAskSave(dst->doc_name);
    sp_state_modal_exit(dst);
    if (choice == LabDontSave) { dst->closing = 1; return 1; }
    return 0;
}

static int may_close(void *user, int interactive)
{
    int aidx = sp_shell_active_doc_idx_mac();
    if (aidx >= 0) return may_close_doc(user, (uint32_t)aidx, interactive);
    return 1;
}

static void refresh_promoted_doc(int slot, SpDocWindow *dw, int force_repaint)
{
    SpAppState *dst;
    if (slot < 0 || slot >= (int)SP_DOCWIN_MAX_DOCS || !dw || !dw->active) return;
    dst = &s_doc_states[slot];
    s_cur_state = dst;
    sp_shell_sync_palette_flags_mac(dst);
    sp_shell_set_state_mac(dst);
    sp_docwin_ensure_gworld_budget_mac(sp_shell_doc_slot_mac(0), SP_DOCWIN_MAX_DOCS, (uint32_t)slot);
    /* Sync ruler offset before checking gw_has_pixels so a GWorld resize triggers tile re-queue. */
    sp_docwin_set_rulers_mac(dw, dst, dst->rulers_visible);
    sp_docwin_ensure_gworld_mac(dw);
    if (force_repaint || !dw->gw_has_pixels || dw->gw_evicted) {
        dw->gw_has_pixels = 0;
        dw->gw_evicted = 0;
        sp_docwin_clear_checkerboard_mac(dw);
    }
    sp_docwin_sync_scrollbars_mac(dw, dst);
    if (dw->is_engine_doc) {
        if (force_repaint || !dw->gw_has_pixels) {
            if (s_engine_phase == SP_EP_READY && s_hybrid_online && s_hybrid.open_ok) {
                if (use_shm_surface()) {
                    (void)ensure_doc_surface(dw);
                    dw->surface_dirty = 1;
                } else {
                    uint32_t vp_gen = 0u;
                    if (dst->doc_w > 0u && dst->doc_h > 0u) {
                        if (SheepHybridOpenViewport(&s_hybrid, SheepHybridMacTransport(),
                                                    (uint16_t)((dst->doc_w > 65535u) ? 65535u : dst->doc_w),
                                                    (uint16_t)((dst->doc_h > 65535u) ? 65535u : dst->doc_h),
                                                    SH_TILE_SIZE, SP_APP_TILE_MAX_INFLIGHT, &vp_gen)) {
                            dw->viewport_gen = vp_gen;
                        } else {
                            dw->viewport_gen = s_hybrid.viewport_gen;
                        }
                    }
                    queue_all_visible(dw);
                }
                s_pending_promote_refresh = 0;
                s_pending_promote_slot = -1;
                s_pending_promote_handle = 0u;
            } else {
                s_pending_promote_refresh = 1;
                s_pending_promote_slot = slot;
                s_pending_promote_handle = dw->engine_handle;
            }
        }
    }
    sp_docwin_inval_canvas_mac(dw);
    sp_docwin_inval_status_mac(dw);
    rebuild_menus_from_schema();
    sp_layers_ui_sync_mac(dst);
    sp_layers_ui_refresh_mac();
    sp_tools_ui_refresh_mac(dst);
}

static void mark_overlay_dirty(int clear_overlay)
{
    if (clear_overlay) {
        memset(&s_overlay, 0, sizeof(s_overlay));
        s_overlay_done_handle = 0u;
        s_overlay_done_rev = 0xFFFFFFFFu;
        sp_docwin_set_overlay_mac(0u, NULL, NULL);
    }
    s_overlay_dirty = 1;
}

static void sync_clone_source_into_overlay(SpDocWindow *dw)
{
    if (s_state.clone_src_set) {
        s_overlay.clone_source.present = 1u;
        s_overlay.clone_source.active = 1u;
        s_overlay.clone_source.x = (double)s_state.clone_src_x;
        s_overlay.clone_source.y = (double)s_state.clone_src_y;
        s_overlay.clone_source.has_radius = 1u;
        s_overlay.clone_source.radius = (double)s_state.brush_size * 0.5;
    } else {
        s_overlay.clone_source.present = 0u;
        s_overlay.clone_source.active = 0u;
    }
    if (dw && dw->is_engine_doc && dw->engine_handle != 0u) {
        sp_docwin_set_overlay_mac(dw->engine_handle, &s_overlay, &s_gesture);
    }
}

static void sync_bezier_from_path(SpDocWindow *dw)
{
    int i;
    int n = s_path.knot_count;
    if (n < 0) n = 0;
    if (n > (int)SHUI_BEZIER_MAX_KNOTS) n = (int)SHUI_BEZIER_MAX_KNOTS;
    s_bezier.count = n;
    s_bezier.closed = (uint8_t)(s_path.closed ? 1u : 0u);
    s_bezier.active_knot = (s_active_path_knot >= 0 && s_active_path_knot < n)
                               ? s_active_path_knot
                               : (n > 0 ? n - 1 : -1);
    for (i = 0; i < n; ++i) {
        const SpPathKnot *k = &s_path.knots[i];
        s_bezier.knots[i].ax = (float)k->ax;
        s_bezier.knots[i].ay = (float)k->ay;
        s_bezier.knots[i].ix = (float)k->ix;
        s_bezier.knots[i].iy = (float)k->iy;
        s_bezier.knots[i].ox = (float)k->ox;
        s_bezier.knots[i].oy = (float)k->oy;
        s_bezier.knots[i].smooth = (uint8_t)(k->smooth ? 1u : 0u);
    }
    sp_layers_ui_set_path_info_mac(s_path.knot_count, s_path.closed);
    if (dw && dw->is_engine_doc && dw->engine_handle != 0u) {
        sp_docwin_set_bezier_mac(dw->engine_handle, &s_bezier);
    } else {
        sp_docwin_set_bezier_mac(0u, NULL);
    }
}

static void sync_action_ui_from_model(void)
{
    int i;
    int n = s_actions.step_count;
    if (n < 0) n = 0;
    if (n > (int)SHUI_ACTION_MAX_STEPS) n = (int)SHUI_ACTION_MAX_STEPS;
    s_action_ui.recording = (uint8_t)(s_actions.recording ? 1u : 0u);
    s_action_ui.step_count = n;
    for (i = 0; i < n; ++i) {
        const char *lbl = s_actions.steps[i].label[0]
                              ? s_actions.steps[i].label
                              : s_actions.steps[i].cmd;
        size_t len = strlen(lbl);
        if (len >= SHUI_ACTION_LABEL_MAX) len = SHUI_ACTION_LABEL_MAX - 1u;
        memcpy(s_action_ui.labels[i], lbl, len);
        s_action_ui.labels[i][len] = '\0';
    }
    if (n == 0) {
        s_action_ui.selected_idx = -1;
        s_action_ui.scroll_idx = 0;
    } else if (s_action_ui.selected_idx >= n) {
        s_action_ui.selected_idx = n - 1;
    } else if (s_action_ui.selected_idx < 0) {
        s_action_ui.selected_idx = 0;
    }
}

static int commit_path_to_engine(SpDocWindow *dw, const char *busy_msg)
{
    int n;
    if (!dw || !dw->is_engine_doc || dw->engine_handle == 0u) return 0;
    n = sp_m10_fmt_path_set(&s_path, s_studio_json, sizeof(s_studio_json));
    if (n <= 0) return 0;
    if (submit_exec_json(s_studio_json, (uint32_t)n, busy_msg)) {
        s_pending_path_overlay = 1;
        mark_overlay_dirty(0);
        return 1;
    }
    return 0;
}

static void pump_updates_once(void)
{
    EventRecord uev;
    int guard = 0;
    while (guard++ < 16 && GetNextEvent(updateMask, &uev)) {
        if (uev.message) dlg_on_update_cb(NULL, (WindowPtr)uev.message);
    }
}

static int adj_kind_for_cmd(int cmd_id)
{
    switch (cmd_id) {
    case SP_CMD_LAYER_ADJ_LEVELS:    return SP_ADJ_LEVELS;
    case SP_CMD_LAYER_ADJ_CURVES:    return SP_ADJ_CURVES;
    case SP_CMD_LAYER_ADJ_HUESAT:    return SP_ADJ_HUE_SATURATION;
    case SP_CMD_LAYER_ADJ_COLORBAL:  return SP_ADJ_COLOR_BALANCE;
    case SP_CMD_LAYER_ADJ_BRIGHTCON: return SP_ADJ_BRIGHTNESS_CONTRAST;
    case SP_CMD_LAYER_ADJ_INVERT:    return SP_ADJ_INVERT;
    case SP_CMD_LAYER_ADJ_POSTERIZE: return SP_ADJ_POSTERIZE;
    case SP_CMD_LAYER_ADJ_THRESHOLD: return SP_ADJ_THRESHOLD;
    default:                         return -1;
    }
}

static void reset_active_path_state(void)
{
    sp_m10_path_clear(&s_path);
    shui_bezier_clear(&s_bezier);
    s_active_path_knot = -1;
    s_active_path_handle = -1;
    s_pending_path_overlay = 0;
    sp_docwin_set_bezier_mac(0u, NULL);
    sp_layers_ui_set_path_info_mac(0, 0);
}

static void record_adj_kind(uint32_t doc_handle, uint64_t layer_id, SpAdjLayerKind kind)
{
    int i;
    if (doc_handle == 0u || layer_id == 0u || kind < 0 || kind >= SP_ADJ_COUNT) return;
    for (i = 0; i < SP_ADJ_KIND_MAP_MAX; ++i) {
        if (s_adj_kinds[i].doc_handle == doc_handle && s_adj_kinds[i].layer_id == layer_id) {
            s_adj_kinds[i].kind = kind;
            return;
        }
    }
    s_adj_kinds[s_adj_kind_next].doc_handle = doc_handle;
    s_adj_kinds[s_adj_kind_next].layer_id = layer_id;
    s_adj_kinds[s_adj_kind_next].kind = kind;
    s_adj_kind_next = (s_adj_kind_next + 1) % SP_ADJ_KIND_MAP_MAX;
}

static int lookup_adj_kind(uint32_t doc_handle, uint64_t layer_id, SpAdjLayerKind *out_kind)
{
    int i;
    if (doc_handle == 0u || layer_id == 0u) return 0;
    for (i = 0; i < SP_ADJ_KIND_MAP_MAX; ++i) {
        if (s_adj_kinds[i].doc_handle == doc_handle && s_adj_kinds[i].layer_id == layer_id) {
            if (out_kind) *out_kind = s_adj_kinds[i].kind;
            return 1;
        }
    }
    return 0;
}

static void clear_adj_kinds_for_doc(uint32_t doc_handle)
{
    int i;
    if (doc_handle == 0u) return;
    for (i = 0; i < SP_ADJ_KIND_MAP_MAX; ++i) {
        if (s_adj_kinds[i].doc_handle == doc_handle) {
            s_adj_kinds[i].doc_handle = 0u;
            s_adj_kinds[i].layer_id = 0u;
        }
    }
}

static int ascii_eq_ci(const char *a, const char *b)
{
    if (!a || !b) return 0;
    while (*a && *b) {
        int ca = (unsigned char)*a++;
        int cb = (unsigned char)*b++;
        if (ca >= 'A' && ca <= 'Z') ca = ca - 'A' + 'a';
        if (cb >= 'A' && cb <= 'Z') cb = cb - 'A' + 'a';
        if (ca != cb) return 0;
    }
    return (*a == '\0' && *b == '\0') ? 1 : 0;
}

static int adj_kind_from_exact_name(const char *name, SpAdjLayerKind *out_kind)
{
    int k;
    if (!name || !name[0]) return 0;
    for (k = 0; k < SP_ADJ_COUNT; ++k) {
        if (ascii_eq_ci(name, sp_m10_adj_kind_label((SpAdjLayerKind)k)) ||
            ascii_eq_ci(name, sp_m10_adj_kind_key((SpAdjLayerKind)k))) {
            if (out_kind) *out_kind = (SpAdjLayerKind)k;
            return 1;
        }
    }
    return 0;
}

static int extract_params_json(const char *exec_json, char *out, size_t cap)
{
    const char *p;
    size_t len;
    if (!exec_json || !out || cap < 3u) return 0;
    p = strstr(exec_json, "\"params\":");
    if (!p) return 0;
    p += 9;
    while (*p == ' ' || *p == '\t') p++;
    len = strlen(p);
    while (len > 0u && (p[len - 1u] == ' ' || p[len - 1u] == '\t' ||
                        p[len - 1u] == '\r' || p[len - 1u] == '\n')) {
        len--;
    }
    if (len < 2u || p[len - 1u] != '}') return 0;
    len--; /* strip outer exec closing '}' */
    if (len == 0u || len >= cap) return 0;
    memcpy(out, p, len);
    out[len] = '\0';
    return 1;
}

static void open_edit_adjustment_dialog(void)
{
    SpDocWindow *dw = sp_shell_active_doc_mac();
    uint32_t doc_h = (dw && dw->is_engine_doc) ? dw->engine_handle : 0u;
    uint64_t lid;
    SpAdjLayerKind kind = SP_ADJ_LEVELS;
    char params_buf[1664];
    char exec_buf[1664];
    const char *use_params = NULL;
    int accepted = 0;
    int len;

    if (s_state.selected_layer >= s_state.layer_count ||
        !s_state.layers[s_state.selected_layer].is_adjustment) {
        return;
    }
    lid = s_state.layers[s_state.selected_layer].id;
    if (!lookup_adj_kind(doc_h, lid, &kind) &&
        !adj_kind_from_exact_name(s_state.layers[s_state.selected_layer].name, &kind)) {
        sp_state_set_status_notice(&s_state,
                                   "Adjustment kind unknown; create a new adjustment layer.", 180u);
        if (dw) sp_docwin_inval_status_mac(dw);
        sp_shell_refresh_all_mac();
        return;
    }
    params_buf[0] = '\0';

    if (kind == SP_ADJ_LEVELS) {
        SpLevelsModel lm;
        sp_levels_init(&lm);
        s_pending_hist_for_modal = 1;
        if (sp_levels_run_modal(&lm, &s_state, &kLevelsCallbacks)) {
            if (sp_levels_encode_params_json(&lm, params_buf, sizeof(params_buf)) > 0) {
                use_params = params_buf;
                accepted = 1;
            }
        }
        s_pending_hist_for_modal = 0;
    } else if (kind == SP_ADJ_CURVES) {
        SpCurvesModel cm;
        sp_curves_init(&cm);
        s_pending_hist_for_modal = 2;
        if (sp_curves_run_modal(&cm, &s_state, &kCurvesCallbacks)) {
            if (sp_curves_encode_params_json(&cm, params_buf, sizeof(params_buf)) > 0) {
                use_params = params_buf;
                accepted = 1;
            }
        }
        s_pending_hist_for_modal = 0;
    } else if (kind == SP_ADJ_HUE_SATURATION) {
        SpHueSatModel hm;
        sp_huesat_init(&hm);
        if (sp_huesat_run_modal(&hm, &s_state, &kHueSatCallbacks)) {
            if (sp_huesat_encode_params_json(&hm, params_buf, sizeof(params_buf)) > 0) {
                use_params = params_buf;
                accepted = 1;
            }
        }
    } else if (kind == SP_ADJ_COLOR_BALANCE) {
        SpColorBalModel cm;
        sp_colorbal_init(&cm);
        if (sp_colorbal_run_modal(&cm, &s_state, &kColorBalCallbacks)) {
            if (sp_colorbal_encode_params_json(&cm, params_buf, sizeof(params_buf)) > 0) {
                use_params = params_buf;
                accepted = 1;
            }
        }
    } else if (kind == SP_ADJ_INVERT) {
        use_params = "{}";
        accepted = 1;
    } else {
        char cmd_name[80];
        int sidx;
        snprintf(cmd_name, sizeof(cmd_name), "image.adjustments.%s", sp_m10_adj_kind_key(kind));
        sidx = sp_schema_find_cmd(&s_schema, cmd_name);
        if (sidx >= 0) {
            SpDialogModel dm;
            if (sp_dialog_model_init(&dm, &s_schema, &s_schema.cmds[sidx],
                                     qd.screenBits.bounds.right, qd.screenBits.bounds.bottom)) {
                if (sp_dialog_run_modal(&dm, &s_state, &kDlgCallbacks)) {
                    if (sp_dialog_encode_exec_json(&dm, exec_buf, sizeof(exec_buf), NULL) > 0 &&
                        extract_params_json(exec_buf, params_buf, sizeof(params_buf))) {
                        use_params = params_buf;
                        accepted = 1;
                    }
                }
            }
        } else {
            use_params = sp_m10_adj_default_params(kind);
            accepted = 1;
        }
    }

    if (accepted) {
        len = sp_m10_fmt_edit_adjustment(lid, kind, use_params, s_studio_json, sizeof(s_studio_json));
        if (len > 0) {
            (void)submit_exec_json(s_studio_json, (uint32_t)len, "Editing adjustment...");
            mark_overlay_dirty(0);
        }
    }
    sp_shell_refresh_all_mac();
}

static void snap_doc_point(const SpDocWindow *dw, int dx, int dy, int *out_x, int *out_y)
{
    if (out_x) *out_x = dx;
    if (out_y) *out_y = dy;
    if (!dw || !dw->is_engine_doc || !s_state.snap_enabled) return;
    {
        double zoom = (dw->zoom_pct > 0) ? (double)dw->zoom_pct : 100.0;
        double tol = 800.0 / zoom;
        double sx = (double)dx, sy = (double)dy;
        uint8_t flags;
        if (tol < 2.0) tol = 2.0;
        flags = shui_snap_point(&s_overlay, (double)dx, (double)dy, tol, &sx, &sy);
        if ((flags & SHUI_SNAP_X) && out_x) *out_x = (int)(sx >= 0.0 ? sx + 0.5 : sx - 0.5);
        if ((flags & SHUI_SNAP_Y) && out_y) *out_y = (int)(sy >= 0.0 ? sy + 0.5 : sy - 0.5);
    }
}

static void on_doc_activated(void *user, uint32_t slot_idx)
{
    SpDocWindow *dw;
    (void)user;
    if (slot_idx >= SP_DOCWIN_MAX_DOCS) return;
    dw = sp_shell_doc_slot_mac(slot_idx);
    if (!dw) return;
    /* Cancel any active inline rename and clear previous doc's thumb/overlay refs. */
    if (s_state.rename_active) {
        sp_layers_ui_cancel_rename_mac(&s_state);
    }
    s_minimap_done_handle = 0u;
    s_minimap_done_rev = 0xFFFFFFFFu;
    memset(s_lthumb_id, 0, sizeof(s_lthumb_id));
    sp_thumb_cache_init(&s_state.thumbs, 0u);
    sp_docwin_set_extra_gworld_bytes_mac(0u);
    sp_info_ui_set_minimap_mac(NULL, 0, 0, 0u);
    sp_layers_ui_clear_thumbs_mac();
    mark_overlay_dirty(1);
    reset_active_path_state();
    s_overlay_tx_preview_pending = 0;
    s_tx_has_base = 0;
    shui_poly_reset(&s_gesture);
    sp_state_poly_reset(&s_state);
    refresh_promoted_doc((int)slot_idx, dw, s_closing_doc_promote ? 1 : 0);
}

static SpAppState *on_doc_state(void *user, uint32_t slot_idx)
{
    (void)user;
    return (slot_idx < SP_DOCWIN_MAX_DOCS) ? &s_doc_states[slot_idx] : &s_doc_states[0];
}

static void open_spec_streaming(const FSSpec *spec)
{
    LONGINT eof_len = 0;
    uint32_t kind;
    SpDocWindow *dw = sp_shell_active_doc_mac();
    int open_in_new_slot = (!dw || dw->is_engine_doc);
    FSSpec fspec;
    if (!spec) return;
    fspec = *spec;
    if (!open_in_new_slot && s_state.dirty && !may_close(NULL, 1)) {
        sp_shell_refresh_all_mac();
        return;
    }
    s_state.closing = 0;
    pascal_to_cstr(fspec.name, s_open_name, sizeof(s_open_name));
    kind = sp_stream_kind_for_filename(s_open_name);
    if (kind == 0u) {
        FInfo fi;
        if (FSpGetFInfo(&fspec, &fi) == noErr) {
            kind = sp_stream_kind_for_hfs_type((uint32_t)fi.fdType);
        }
    }
    if (kind == 0u) kind = SP_STREAM_KIND_OPEN_PCRAFT;
    s_open_kind = kind;

    close_open_file();
    if (FSpOpenDF(&fspec, fsRdPerm, &s_open_ref) != noErr) { s_open_ref = 0; return; }
    if (GetEOF(s_open_ref, &eof_len) != noErr || eof_len <= 0) { close_open_file(); return; }
    s_open_eof = (uint32_t)eof_len;

    s_open_allocated_slot = 0;
    s_open_doc_slot = sp_shell_active_doc_idx_mac();
    if (open_in_new_slot) {
        int slot = sp_shell_open_doc_slot_mac(s_open_name, &s_layout);
        if (slot < 0) {
            close_open_file();
            s_open_doc_slot = -1;
            sp_state_set_status(&s_state, "Max 4 open documents. Close one first.");
            sp_shell_refresh_all_mac();
            return;
        }
        sp_state_init(&s_doc_states[slot]);
        sp_shell_sync_palette_flags_mac(&s_doc_states[slot]);
        s_cur_state = &s_doc_states[slot];
        sp_shell_set_state_mac(s_cur_state);
        dw = sp_shell_doc_slot_mac((uint32_t)slot);
        s_open_doc_slot = slot;
        s_open_allocated_slot = 1;
    }
    if (!is_engine_ready(NULL)) {
        /* Queue Finder odoc open until engine handshake finishes. */
        s_open_after_connect = 1;
        sp_state_set_status(&s_state, "Connecting engine to open document...");
        sp_shell_refresh_all_mac();
        return;
    }
    if (dw && dw->inflight.count > 0) {
        dw->tile_q_head = dw->tile_q_tail;
        s_deferred_op = SP_DEF_OPEN;
        s_engine_phase = SP_EP_DRAIN_TILES;
        s_phase_start_ticks = TickCount();
        return;
    }
    begin_open_stream();
}

static void on_open_doc_ae(void *user, const FSSpec *spec)
{
    (void)user;
    open_spec_streaming(spec);
}

static void open_about_dialog(void)
{
    Rect r, screen = qd.screenBits.bounds;
    int w = 340, h = 166;
    int x = (screen.right - w) / 2;
    int y = (screen.bottom - h) / 2;
    WindowPtr win = NULL;
    ControlHandle ok_btn = NULL;
    Str255 t;
    GrafPtr saved;
    int done = 0;

    if (y < 48) y = 48;
    SetRect(&r, (short)x, (short)y, (short)(x + w), (short)(y + h));
    /* kMovableModalClass = 2 */
    if (CreateNewWindow(2u, 0u, &r, &win) != 0 || !win) return;
    LabPString(t, "About SheepPhoto");
    SetWTitle(win, t);
    (void)SetThemeWindowBackground(win, kThemeBrushDialogBackgroundActive, true);
    GetPort(&saved);
    SetPort(win);
    LabPString(t, "OK");
    SetRect(&r, (short)(w - 86), (short)(h - 34), (short)(w - 16), (short)(h - 14));
    ok_btn = NewControl(win, &r, t, true, 0, 0, 1, SP_CTRL_PUSH_BUTTON, 1);
    ShowWindow(win);
    SelectWindow(win);

    sp_state_modal_enter(&s_state);
    while (!done) {
        EventRecord ev;
        unsigned delay = dlg_cooperative_idle_cb(NULL);
        if (delay == 0u || delay > 15u) delay = 2u;
        if (!WaitNextEvent(everyEvent, &ev, delay, NULL)) continue;
        if (ev.what == updateEvt) {
            WindowPtr uw = (WindowPtr)ev.message;
            if (uw == win) {
                unsigned long bg = LabSurface();
                unsigned long fg = LabText();
                unsigned cmd_count = (s_schema.cmd_count > 0u) ? (unsigned)s_schema.cmd_count : 176u;
                char line[64];
                BeginUpdate(win);
                boxFill(0, 0, w, h, bg);
                font(14, bold, fg);
                label(20, 32, "SheepPhoto");
                font(9, normal, fg);
                label(20, 54, "Classic Mac OS 9 Photo Editor");
                boxFill(20, 64, w - 40, 1, shade);
                snprintf(line, sizeof(line), "Engine: PhotoCraft %s (wasm32)",
                         (s_caps_ok && s_caps.photocraft_version[0]) ? s_caps.photocraft_version : "0.24.6");
                label(20, 84, line);
                snprintf(line, sizeof(line), "%s  |  %u commands",
                         use_shm_surface() ? "Hybrid ABI 1.1 (SHM)" : "Hybrid ABI 1.0 (tiles)",
                         cmd_count);
                label(20, 102, line);
                label(20, 120, "16 MiB SIZE partition (6 MiB GWorld budget)");
                ForeColor(blackColor);
                BackColor(whiteColor);
                DrawControls(win);
                EndUpdate(win);
            } else {
                sp_shell_handle_update_mac(uw);
            }
        } else if (ev.what == mouseDown) {
            WindowPtr hit = NULL;
            short part = FindWindow(ev.where, &hit);
            if (hit == win && part == inDrag) {
                Rect drag_r = screen;
                drag_r.top += 20;
                DragWindow(win, ev.where, &drag_r);
            } else if (hit == win && part == inContent) {
                Point local = ev.where;
                ControlHandle c = NULL;
                SetPort(win);
                GlobalToLocal(&local);
                if (FindControl(local, win, &c) && c == ok_btn && TrackControl(c, local, NULL)) {
                    done = 1;
                }
            }
        } else if (ev.what == keyDown) {
            int ch = ev.message & 0xFF;
            if (ch == 13 || ch == 3 || ch == 27 || ((ev.modifiers & cmdKey) && ch == '.')) {
                done = 1;
            }
        }
    }
    sp_state_modal_exit(&s_state);
    KillControls(win);
    DisposeWindow(win);
    SetPort(saved);
    sp_shell_ensure_doc_hilite_mac();
}

static void open_info_dialog(const char *title, const char *const *lines, int line_count)
{
    Rect r, screen = qd.screenBits.bounds;
    int w = 400;
    int h = 76 + line_count * 16;
    int x = (screen.right - w) / 2;
    int y = (screen.bottom - h) / 2;
    WindowPtr win = NULL;
    ControlHandle ok_btn = NULL;
    Str255 t;
    GrafPtr saved;
    int done = 0;

    if (h < 140) h = 140;
    if (h > 360) h = 360;
    if (y < 48) y = 48;
    SetRect(&r, (short)x, (short)y, (short)(x + w), (short)(y + h));
    if (CreateNewWindow(2u, 0u, &r, &win) != 0 || !win) return;
    LabPString(t, title);
    SetWTitle(win, t);
    (void)SetThemeWindowBackground(win, kThemeBrushDialogBackgroundActive, true);
    GetPort(&saved);
    SetPort(win);
    LabPString(t, "OK");
    SetRect(&r, (short)(w - 86), (short)(h - 32), (short)(w - 16), (short)(h - 12));
    ok_btn = NewControl(win, &r, t, true, 0, 0, 1, SP_CTRL_PUSH_BUTTON, 1);
    ShowWindow(win);
    SelectWindow(win);

    sp_state_modal_enter(&s_state);
    while (!done) {
        EventRecord ev;
        unsigned delay = dlg_cooperative_idle_cb(NULL);
        if (delay == 0u || delay > 15u) delay = 2u;
        if (!WaitNextEvent(everyEvent, &ev, delay, NULL)) continue;
        if (ev.what == updateEvt) {
            WindowPtr uw = (WindowPtr)ev.message;
            if (uw == win) {
                unsigned long bg = LabSurface();
                unsigned long fg = LabText();
                int i;
                BeginUpdate(win);
                boxFill(0, 0, w, h, bg);
                font(11, bold, fg);
                label(18, 26, (char *)title);
                boxFill(18, 34, w - 36, 1, shade);
                font(9, normal, fg);
                for (i = 0; i < line_count; ++i) {
                    clipped(18, 52 + i * 16, w - 36, (char *)lines[i]);
                }
                ForeColor(blackColor);
                BackColor(whiteColor);
                DrawControls(win);
                EndUpdate(win);
            } else {
                sp_shell_handle_update_mac(uw);
            }
        } else if (ev.what == mouseDown) {
            WindowPtr hit = NULL;
            short part = FindWindow(ev.where, &hit);
            if (hit == win && part == inDrag) {
                Rect drag_r = screen;
                drag_r.top += 20;
                DragWindow(win, ev.where, &drag_r);
            } else if (hit == win && part == inContent) {
                Point local = ev.where;
                ControlHandle c = NULL;
                SetPort(win);
                GlobalToLocal(&local);
                if (FindControl(local, win, &c) && c == ok_btn && TrackControl(c, local, NULL)) {
                    done = 1;
                }
            }
        } else if (ev.what == keyDown) {
            int ch = ev.message & 0xFF;
            if (ch == 13 || ch == 3 || ch == 27 || ((ev.modifiers & cmdKey) && ch == '.')) {
                done = 1;
            }
        }
    }
    sp_state_modal_exit(&s_state);
    KillControls(win);
    DisposeWindow(win);
    SetPort(saved);
    sp_shell_ensure_doc_hilite_mac();
}

static void open_capabilities_dialog(void)
{
    char b0[88], b1[88], b2[88], b3[88], b4[88], b5[88], b6[88];
    const char *lines[7];
    snprintf(b0, sizeof(b0), "Engine: PhotoCraft %s  (variant: %s)",
             (s_caps_ok && s_caps.photocraft_version[0]) ? s_caps.photocraft_version : "0.24.6",
             (s_caps_ok && s_caps.engine_variant[0]) ? s_caps.engine_variant : "offline");
    snprintf(b1, sizeof(b1), "Schema commands: %u  (%s)",
             (unsigned)s_schema.cmd_count,
             use_shm_surface() ? "Hybrid ABI 1.1 SHM" : "Hybrid ABI 1.0 tiles");
    if (s_ui_ops_ok) {
        snprintf(b2, sizeof(b2), "ui_ops: m=0x%04X x=0x%04X i=0x%04X t=0x%04X o=0x%04X",
                 (unsigned)s_ui_ops.ui_manifest, (unsigned)s_ui_ops.exec,
                 (unsigned)s_ui_ops.inspect, (unsigned)s_ui_ops.thumbnail,
                 (unsigned)s_ui_ops.overlay);
    } else {
        snprintf(b2, sizeof(b2), "ui_ops: not reported by engine");
    }
    if (s_ui_manifest_ok) {
        snprintf(b3, sizeof(b3), "OP_UI_MANIFEST: OK (%u bytes, v%s)",
                 (unsigned)s_ui_manifest_bytes, s_ui_manifest.ui_version);
        snprintf(b4, sizeof(b4), "Manifest: %u menus (%u total), %u flyout groups (%u tools)",
                 (unsigned)s_ui_manifest.top_menu_count,
                 (unsigned)s_ui_manifest.menu_count,
                 (unsigned)s_ui_manifest.tool_group_count,
                 (unsigned)s_ui_manifest.tool_count);
        snprintf(b5, sizeof(b5), "Manifest: %u dock panels, %u dialogs, %u taskbar groups",
                 (unsigned)s_ui_manifest.dock_panel_count,
                 (unsigned)s_ui_manifest.dialog_count,
                 (unsigned)s_ui_manifest.taskbar_group_count);
    } else {
        snprintf(b3, sizeof(b3), "OP_UI_MANIFEST: unavailable");
        snprintf(b4, sizeof(b4), "%s", s_ui_manifest_err[0] ? s_ui_manifest_err : "Connect to engine to fetch manifest.");
        snprintf(b5, sizeof(b5), "Fallback: built-in 10-menu bar + 18 flyout groups");
    }
    snprintf(b6, sizeof(b6), "Live GWorld thumb bytes: %u / %u budget",
             (unsigned)s_state.thumbs.thumb_bytes, (unsigned)SP_GWORLD_BUDGET_BYTES);
    lines[0] = b0; lines[1] = b1; lines[2] = b2; lines[3] = b3;
    lines[4] = b4; lines[5] = b5; lines[6] = b6;
    open_info_dialog("Engine Capabilities", lines, 7);
}

static void open_shortcuts_dialog(void)
{
    static const char *const kLines[9] = {
        "V Move    M Marquee    L Lasso    W Wand    C Crop",
        "B Brush   E Eraser     G Fill/Grad   I Eyedropper",
        "T Type    H Hand       Z Zoom     Space+Drag Pan",
        "Shift+<key>: Cycle tool within its flyout group",
        "Option/Control-click or hold tool slot: Flyout menu",
        "[ / ]: Brush size -/+    X: Swap FG/BG   D: Default B/W",
        "Cmd+Z Undo   Cmd+Shift+Z Redo   Cmd+R Rulers",
        "Double-click layer name: Inline rename (Enter/Esc)",
        "Drag layer row: Reorder layer with insertion line"
    };
    open_info_dialog("Keyboard Shortcuts", kLines, 9);
}

static void dispose_thumb_gworlds(void)
{
    int i;
    if (s_minimap_gw) {
        DisposeGWorld(s_minimap_gw);
        s_minimap_gw = NULL;
    }
    s_minimap_w = 0;
    s_minimap_h = 0;
    s_minimap_done_rev = 0xFFFFFFFFu;
    s_minimap_done_handle = 0u;
    sp_info_ui_set_minimap_mac(NULL, 0, 0, 0u);
    for (i = 0; i < (int)SP_MAX_LAYERS; ++i) {
        if (s_lthumb_gw[i]) {
            DisposeGWorld(s_lthumb_gw[i]);
            s_lthumb_gw[i] = NULL;
        }
        s_lthumb_id[i] = 0u;
        s_lthumb_w[i] = 0;
        s_lthumb_h[i] = 0;
        s_lthumb_rev[i] = 0xFFFFFFFFu;
    }
    sp_layers_ui_clear_thumbs_mac();
    sp_thumb_cache_init(&s_state.thumbs, 0u);
    sp_docwin_set_extra_gworld_bytes_mac(0u);
}

static int ensure_thumb_gworld(GWorldPtr *io_gw, int *io_w, int *io_h, int w, int h)
{
    Rect r;
    if (!io_gw || w <= 0 || h <= 0 || w > 64 || h > 64) return 0;
    if (*io_gw && *io_w == w && *io_h == h) return 1;
    if (*io_gw) {
        DisposeGWorld(*io_gw);
        *io_gw = NULL;
        *io_w = 0;
        *io_h = 0;
    }
    SetRect(&r, 0, 0, (short)w, (short)h);
    if (NewGWorld(io_gw, 32, &r, NULL, NULL, 0) != noErr || !*io_gw) {
        *io_gw = NULL;
        return 0;
    }
    *io_w = w;
    *io_h = h;
    return 1;
}

static int maybe_start_next_thumbnail(SpDocWindow *dw)
{
    int aidx = sp_shell_active_doc_idx_mac();
    uint32_t thumb_op = (s_ui_ops_ok && s_ui_ops.thumbnail != 0u)
                            ? (uint32_t)s_ui_ops.thumbnail
                            : (uint32_t)SP_OP_THUMBNAIL;
    uint32_t i;
    if (!dw || aidx < 0 || !dw->is_engine_doc || dw->engine_handle == 0u) return 0;
    if (dw->inflight.count > 0 || dw->tile_q_head != dw->tile_q_tail) return 0;
    if (s_state.in_modal || s_state.pending_op != SP_PEND_NONE) return 0;
    if (s_state.doc_w == 0u || s_state.doc_h == 0u) return 0;
    if (!sp_thumb_cache_within_budget(&s_state.thumbs)) return 0;

    /* Priority 1: Navigator minimap (<= 64x64). */
    if (s_minimap_done_handle != dw->engine_handle || s_minimap_done_rev != s_state.doc_rev) {
        int n = snprintf(s_req_json, sizeof(s_req_json),
                         "{\"target\":\"doc\",\"max_dim\":64}");
        if (n > 0 && submit_op_for_slot(aidx, thumb_op, s_req_json, (uint32_t)n, NULL, 0)) {
            s_engine_phase = SP_EP_THUMB_WAIT;
            s_thumb_req_kind = 1;
            s_thumb_req_lid = 0u;
            s_thumb_req_rev = s_state.doc_rev;
            s_thumb_req_handle = dw->engine_handle;
            return 1;
        }
    }

    /* Priority 2: Visible layer thumbnails (<= 24x24, bounded slots). */
    for (i = 0; i < s_state.layer_count && i < SP_MAX_LAYERS; ++i) {
        const SpLayer *ly = &s_state.layers[i];
        if (s_lthumb_id[i] != ly->id || s_lthumb_rev[i] != s_state.doc_rev) {
            char idbuf[24];
            int n;
            sp_fmt_u64(idbuf, ly->id);
            n = snprintf(s_req_json, sizeof(s_req_json),
                         "{\"target\":\"layer\",\"layer_id\":%s,\"max_dim\":24}",
                         idbuf);
            if (n > 0 && submit_op_for_slot(aidx, thumb_op, s_req_json, (uint32_t)n, NULL, 0)) {
                s_engine_phase = SP_EP_THUMB_WAIT;
                s_thumb_req_kind = 2;
                s_thumb_req_lid = ly->id;
                s_thumb_req_rev = s_state.doc_rev;
                s_thumb_req_handle = dw->engine_handle;
                return 1;
            }
        }
    }
    return 0;
}

static void maybe_start_overlay_fetch(SpDocWindow *dw)
{
    int aidx = sp_shell_active_doc_idx_mac();
    uint32_t ovl_op = (s_ui_ops_ok && s_ui_ops.overlay != 0u)
                          ? (uint32_t)s_ui_ops.overlay
                          : (uint32_t)SP_OP_OVERLAY;
    if (!dw || aidx < 0 || !dw->is_engine_doc || dw->engine_handle == 0u) return;
    if (dw->inflight.count > 0 || dw->tile_q_head != dw->tile_q_tail) return;
    if (s_state.in_modal || s_state.pending_op != SP_PEND_NONE) return;
    if (s_state.doc_w == 0u || s_state.doc_h == 0u) return;
    if (!s_overlay_dirty &&
        s_overlay_done_handle == dw->engine_handle &&
        s_overlay_done_rev == s_state.doc_rev) {
        return;
    }
    if (submit_op_for_slot(aidx, ovl_op, NULL, 0u, NULL, 0)) {
        s_overlay_req_handle = dw->engine_handle;
        s_engine_phase = SP_EP_OVERLAY_WAIT;
    }
}

static void on_guide_add_cb(void *user, char axis, int doc_pos)
{
    SpDocWindow *dw = sp_shell_active_doc_mac();
    int limit, n;
    (void)user;
    if (!dw || !dw->is_engine_doc || !s_state.doc_loaded || s_state.in_modal) return;
    limit = (axis == 'v') ? (int)s_state.doc_w : (int)s_state.doc_h;
    if (doc_pos < 0) doc_pos = 0;
    if (limit > 0 && doc_pos > limit) doc_pos = limit;
    n = sp_wire_fmt_guide_add(s_req_json, sizeof(s_req_json),
                              (axis == 'v') ? "v" : "h", (double)doc_pos);
    if (n > 0 && submit_exec_json(s_req_json, (uint32_t)n, "Adding guide...")) {
        s_state.guides_visible = 1;
        s_state.guide_count++;
        mark_overlay_dirty(0);
    }
}

static void on_space_spring_cb(void *user, int is_down)
{
    SpDocWindow *dw = sp_shell_active_doc_mac();
    (void)user;
    if (is_down && !s_spring_hand_active) {
        s_spring_hand_active = 1;
        (void)shui_gesture_spring_down(&s_gesture, SHUI_SPRING_SPACE);
        sp_state_set_status_notice(&s_state, "Hand (Space)", 60u);
        if (dw) sp_docwin_inval_status_mac(dw);
    } else if (!is_down && s_spring_hand_active) {
        s_spring_hand_active = 0;
        (void)shui_gesture_spring_up(&s_gesture, SHUI_SPRING_SPACE);
        if (s_state.status_sticky_ticks > 0u) {
            sp_state_set_status(&s_state, sp_tool_name(s_state.active_tool));
        }
        if (dw) sp_docwin_inval_status_mac(dw);
    }
}

static void on_pan_set_cb(void *user, int pan_x, int pan_y)
{
    SpDocWindow *dw = sp_shell_active_doc_mac();
    (void)user;
    if (!dw || !s_state.doc_loaded) return;
    (void)sp_state_set_pan(&s_state, pan_x, pan_y);
    dw->scroll_x = pan_x;
    dw->scroll_y = pan_y;
    sp_docwin_sync_scrollbars_mac(dw, &s_state);
    sp_docwin_inval_canvas_mac(dw);
    sp_docwin_inval_rulers_mac(dw);
    sp_info_ui_refresh_mac(&s_state);
    if (dw->is_engine_doc) {
        queue_all_visible(dw);
    }
}

static void on_zoom_set_cb(void *user, int zoom_pct)
{
    SpDocWindow *dw = sp_shell_active_doc_mac();
    (void)user;
    if (!dw || !s_state.doc_loaded) return;
    if (sp_state_set_zoom(&s_state, zoom_pct)) {
        dw->zoom_pct = s_state.zoom_pct;
        sp_docwin_sync_scrollbars_mac(dw, &s_state);
        send_view_scale(dw);
        queue_all_visible(dw);
        sp_shell_refresh_all_mac();
    }
}

static void on_color_changed_cb(void *user)
{
    (void)user;
    sp_tools_ui_refresh_mac(&s_state);
}

static void run_open_dialog(void)
{
    NavDialogOptions opt;
    LabReply rep;
    FSSpec spec;
    LONGINT eof_len = 0;
    GrafPtr port;
    OSErr e;
    uint32_t kind;
    SpDocWindow *dw = sp_shell_active_doc_mac();
    int open_in_new_slot = (!dw || dw->is_engine_doc);

    if (!open_in_new_slot && s_state.dirty && !may_close(NULL, 1)) { sp_shell_refresh_all_mac(); return; }
    s_state.closing = 0;
    if (!is_engine_ready(NULL)) {
        sp_state_set_status(&s_state, "Open requires connected 1.0 engine.");
        sp_shell_refresh_all_mac();
        return;
    }
    memset(&opt, 0, sizeof(opt));
    memset(&rep, 0, sizeof(rep));
    sp_state_modal_enter(&s_state);
    e = NavGetDefaultDialogOptions(&opt);
    if (!e) {
        LabPString(opt.windowTitle, "Open / Import Image");
        LabPString(opt.message, "Accepts .pcraft, PNG, JPEG, TIFF, WebP, GIF, BMP, PSD/PSB.");
        GetPort(&port);
        e = NavGetFile(NULL, &rep.api, &opt, NULL, NULL, NULL, NULL, NULL);
        SetPort(port);
    }
    sp_state_modal_exit(&s_state);
    if (e != noErr || !rep.api.validRecord) {
        if (e == noErr) NavDisposeReply(&rep.api);
        return;
    }
    e = LabSelection(&rep, &spec);
    NavDisposeReply(&rep.api);
    if (e != noErr) return;

    pascal_to_cstr(spec.name, s_open_name, sizeof(s_open_name));
    kind = sp_stream_kind_for_filename(s_open_name);
    if (kind == 0u) kind = SP_STREAM_KIND_OPEN_PCRAFT;
    s_open_kind = kind;

    close_open_file();
    if (FSpOpenDF(&spec, fsRdPerm, &s_open_ref) != noErr) { s_open_ref = 0; return; }
    if (GetEOF(s_open_ref, &eof_len) != noErr || eof_len <= 0) { close_open_file(); return; }
    s_open_eof = (uint32_t)eof_len;

    s_open_allocated_slot = 0;
    s_open_doc_slot = sp_shell_active_doc_idx_mac();
    if (open_in_new_slot) {
        int slot = sp_shell_open_doc_slot_mac(s_open_name, &s_layout);
        if (slot < 0) {
            close_open_file();
            s_open_doc_slot = -1;
            sp_state_set_status(&s_state, "Max 4 open documents. Close one first.");
            sp_shell_refresh_all_mac();
            return;
        }
        sp_state_init(&s_doc_states[slot]);
        sp_shell_sync_palette_flags_mac(&s_doc_states[slot]);
        s_cur_state = &s_doc_states[slot];
        sp_shell_set_state_mac(s_cur_state);
        dw = sp_shell_doc_slot_mac((uint32_t)slot);
        s_open_doc_slot = slot;
        s_open_allocated_slot = 1;
    }
    if (dw && dw->inflight.count > 0) {
        dw->tile_q_head = dw->tile_q_tail;
        s_deferred_op = SP_DEF_OPEN;
        s_engine_phase = SP_EP_DRAIN_TILES;
        s_phase_start_ticks = TickCount();
        return;
    }
    begin_open_stream();
}

static void run_save_or_export_dialog(uint32_t kind, const char *suffix, const char *meta_json)
{
    NavDialogOptions opt;
    LabReply rep;
    FSSpec dest_spec;
    GrafPtr port;
    OSErr e;
    char suggested[SP_DOC_NAME_MAX + 12];
    int exists = 0;
    uint64_t ex_size = 0;
    SpDocWindow *dw = sp_shell_active_doc_mac();

    if (s_deferred_op != SP_DEF_NONE) {
        sp_state_set_status(&s_state, "Another open/save is already pending.");
        sp_shell_refresh_all_mac();
        return;
    }
    if (!s_state.doc_loaded || !dw || !dw->is_engine_doc || !is_engine_ready(NULL)) {
        sp_state_set_status(&s_state, "Save/Export requires an open 1.0 engine document.");
        sp_shell_refresh_all_mac();
        return;
    }

    s_save_kind = kind;
    if (meta_json && meta_json[0]) {
        snprintf(s_save_meta, sizeof(s_save_meta), "%s", meta_json);
        s_save_meta_len = (uint32_t)strlen(s_save_meta);
    } else {
        s_save_meta[0] = '\0';
        s_save_meta_len = 0;
    }

    memset(&opt, 0, sizeof(opt));
    memset(&rep, 0, sizeof(rep));
    {
        char stem[SP_DOC_NAME_MAX];
        sp_strip_doc_ext(s_state.doc_name, stem, sizeof(stem));
        snprintf(suggested, sizeof(suggested), "%s%s", stem, suffix);
    }

    sp_state_modal_enter(&s_state);
    e = NavGetDefaultDialogOptions(&opt);
    if (!e) {
        opt.dialogOptionFlags |= kNavNoTypePopup;
        LabPString(opt.savedFileName, suggested);
        LabPString(opt.windowTitle,
                   (kind == SP_STREAM_KIND_SAVE_PCRAFT) ? "Save Copy (.pcraft)" : "Export Image");
        GetPort(&port);
        e = NavPutFile(NULL, &rep.api, &opt, NULL, SP_DOC_TYPE, SP_CREATOR, NULL);
        SetPort(port);
    }
    sp_state_modal_exit(&s_state);
    if (e != noErr || !rep.api.validRecord) {
        if (e == noErr) NavDisposeReply(&rep.api);
        return;
    }
    if (rep.api.replacing) {
        NavDisposeReply(&rep.api);
        sp_state_set_status(&s_state, "Refused overwrite (dupFNErr). Choose a new name.");
        sp_shell_refresh_all_mac();
        return;
    }
    e = LabSelection(&rep, &dest_spec);
    NavDisposeReply(&rep.api);
    if (e != noErr) return;

    pascal_to_cstr(dest_spec.name, s_save_name, sizeof(s_save_name));
    if (!sp_journal_valid_name(s_save_name)) return;
    s_save_vref = dest_spec.vRefNum;
    s_save_par_id = dest_spec.parID;
    s_journal_folder.vref = s_save_vref;
    s_journal_folder.dir_id = s_save_par_id;
    if (mac_j_exists(&s_journal_folder, "vol", s_save_name, &exists, &ex_size) != SP_JE_OK || exists) {
        sp_state_set_status(&s_state, "Refused overwrite (dupFNErr). Choose a new name.");
        sp_shell_refresh_all_mac();
        return;
    }
    s_save_doc_slot = sp_shell_active_doc_idx_mac();
    s_save_doc_handle = dw->engine_handle;
    s_save_rev = s_state.doc_rev;
    if (s_engine_phase != SP_EP_READY || dw->inflight.count > 0) {
        dw->tile_q_head = dw->tile_q_tail;
        s_deferred_op = SP_DEF_SAVE;
        if (s_engine_phase == SP_EP_READY) {
            s_engine_phase = SP_EP_DRAIN_TILES;
            s_phase_start_ticks = TickCount();
        }
        return;
    }
    begin_save_stream();
}

static void run_export_with_dialog(uint32_t kind, const char *suffix)
{
    const SpSchemaCmd *cmd = sp_dialog_builtin_export_cmd(kind, &s_scratch_schema);
    SpDialogModel dm;
    char meta[256];
    if (cmd && cmd->param_count > 0) {
        if (!sp_dialog_model_init(&dm, &s_scratch_schema, cmd,
                                  qd.screenBits.bounds.right, qd.screenBits.bounds.bottom)) {
            sp_state_set_status(&s_state, "Could not open export dialog.");
            sp_shell_refresh_all_mac();
            return;
        }
        if (!sp_dialog_run_modal(&dm, &s_state, &kDlgCallbacks)) {
            sp_shell_refresh_all_mac();
            return;
        }
        sp_shell_refresh_all_mac();
        if (sp_dialog_encode_params_json(&dm, meta, sizeof(meta)) < 0) {
            sp_state_set_status(&s_state, "Could not encode export options.");
            sp_shell_refresh_all_mac();
            return;
        }
        run_save_or_export_dialog(kind, suffix, meta);
    } else {
        run_save_or_export_dialog(kind, suffix, NULL);
    }
}

static void run_recovery_check(void)
{
    SpJournalRecoveryReport rep;
    int rc = sp_journal_recover(&kMacJournalIO, "vol", &rep);
    if (!rep.had_journal) sp_state_set_status(&s_state, "Ready. No pending save journal.");
    else if (rc == SP_JE_CORRUPT_JOURNAL) sp_state_set_status(&s_state, "Corrupt save journal left untouched.");
    else if (rep.action == SP_REC_NEEDS_TARGET) sp_state_set_status(&s_state, "Recovery deferred: target unavailable.");
    else if (rep.action == SP_REC_KEPT_VERIFIED_TEMP) sp_state_set_status(&s_state, "Recovered verified temp file.");
    else if (rep.action == SP_REC_REMOVED_ORPHAN_TEMP) sp_state_set_status(&s_state, "Removed orphaned partial temp file.");
    else if (rep.action == SP_REC_CONFIRMED_COMMITTED) sp_state_set_status(&s_state, "Prior Save Copy confirmed committed.");
}

static void abort_active_save(const char *msg)
{
    SpJournalReconcileReport rrep;
    SpAppState *sst = NULL;
    (void)resolve_live_slot(s_save_doc_slot, s_save_doc_handle, &sst);
    if (!sst) sst = &s_state;
    if (s_save_tx_started) {
        (void)sp_journal_abort_worker(&s_save_tx, &kMacJournalIO,
                                      sst->doc_rev, &sst->dirty, &rrep);
        s_save_tx_started = 0;
    }
    (void)SheepHybridStreamCancel(&s_stream, &s_hybrid, SheepHybridMacTransport(), NULL);
    (void)sp_state_finish_pending(sst, sst->pending_req_id, sst->doc_rev, 0);
    s_save_doc_slot = -1;
    s_save_doc_handle = 0u;
    s_engine_phase = s_hybrid.open_ok ? SP_EP_READY : SP_EP_OFFLINE;
    sp_state_set_status(sst, msg);
    sp_shell_refresh_all_mac();
}

/* --- Command routing --- */

static void on_command(void *user, int cmd_id)
{
    SpDocWindow *dw = sp_shell_active_doc_mac();
    (void)user;

    if (cmd_id == SP_CMD_ABOUT) {
        open_about_dialog();
        return;
    }
    if (cmd_id == SP_CMD_HELP_CAPABILITIES) {
        open_capabilities_dialog();
        return;
    }
    if (cmd_id == SP_CMD_HELP_SHORTCUTS) {
        open_shortcuts_dialog();
        return;
    }
    if (cmd_id == SP_CMD_VIEW_RULERS) {
        s_state.rulers_visible = !s_state.rulers_visible;
        if (dw) {
            sp_docwin_set_rulers_mac(dw, &s_state, s_state.rulers_visible);
            if (dw->is_engine_doc && !dw->gw_has_pixels) {
                if (s_engine_phase == SP_EP_READY && s_hybrid_online && s_hybrid.open_ok) {
                    bump_and_clear_inflight(dw, &s_state);
                    send_view_scale(dw);
                    queue_all_visible(dw);
                } else {
                    int slot = sp_shell_active_doc_idx_mac();
                    if (slot >= 0) {
                        s_pending_promote_refresh = 1;
                        s_pending_promote_slot = slot;
                        s_pending_promote_handle = dw->engine_handle;
                    }
                }
            }
        }
        sp_state_set_status(&s_state, s_state.rulers_visible ? "Rulers shown." : "Rulers hidden.");
        sp_shell_refresh_all_mac();
        return;
    }
    if (cmd_id == SP_CMD_FILTER_GALLERY) {
        open_filter_gallery_dialog();
        return;
    }
    if (cmd_id == SP_OPT_CMD_INSERT_TEXT) {
        open_text_dialog(0, (float)(s_state.doc_w / 2u), (float)(s_state.doc_h / 2u));
        return;
    }
    if (cmd_id == SP_OPT_CMD_CROP_COMMIT) {
        if (dw && dw->crop.active) {
            SpCropState saved_crop = dw->crop;
            int n = sp_crop_fmt_exec(&dw->crop, s_req_json, sizeof(s_req_json));
            if (n > 0 && submit_exec_json(s_req_json, (uint32_t)n, "Cropping...")) {
                dw->crop.active = 0;
                if (s_state.has_selection) s_pending_sel_refresh = 1;
            } else {
                dw->crop = saved_crop;
            }
            sp_shell_refresh_all_mac();
        }
        return;
    }
    if (cmd_id == SP_OPT_CMD_CROP_CANCEL) {
        if (dw && dw->crop.active) {
            dw->crop.active = 0;
            sp_state_set_status(&s_state, "Crop canceled.");
            sp_shell_refresh_all_mac();
        }
        return;
    }
    if (cmd_id == SP_OPT_CMD_CENTER_LAYER) {
        sp_state_set_status(&s_state, "Layer bounds unavailable; drag on canvas.");
        if (dw) sp_docwin_inval_status_mac(dw);
        return;
    }
    if (cmd_id == SP_CMD_CANCEL) {
        uint32_t target = sp_state_request_cancel(&s_state);
        if (s_engine_phase == SP_EP_OPEN_UPLOAD || s_engine_phase == SP_EP_OPEN_COMMIT) {
            close_open_file();
            (void)SheepHybridStreamCancel(&s_stream, &s_hybrid, SheepHybridMacTransport(), NULL);
            (void)sp_state_finish_pending(&s_state, target, s_state.doc_rev, 0);
            s_engine_phase = s_hybrid.open_ok ? SP_EP_READY : SP_EP_OFFLINE;
        } else if (s_engine_phase == SP_EP_SAVE_WAIT_CREDIT ||
                   s_engine_phase == SP_EP_SAVE_STREAM ||
                   s_engine_phase == SP_EP_SAVE_COMMIT) {
            abort_active_save("Save/Export canceled. Edits preserved.");
            return;
        } else if (target && s_hybrid_online) {
            (void)SheepHybridCancel(&s_hybrid, SheepHybridMacTransport(), target, NULL);
        }
        sp_shell_refresh_all_mac();
        return;
    }

    if (cmd_id == SP_CMD_WIN_RESET_LAYOUT) {
        sp_state_compute_layout(qd.screenBits.bounds.right, qd.screenBits.bounds.bottom, &s_layout);
        sp_shell_reset_layout_mac(&s_layout);
        if (dw && dw->is_engine_doc && !dw->gw_has_pixels && s_engine_phase == SP_EP_READY) {
            queue_all_visible(dw);
        }
        return;
    }
    if (cmd_id == SP_CMD_PREVIEW_TOGGLE) {
        s_state.preview_enabled = !s_state.preview_enabled;
        sp_shell_sync_menus_mac();
        return;
    }
    if (cmd_id == SP_CMD_PREVIEW_CLEAR) {
        submit_simple_exec("preview.clear", "{}", "Cleared preview.");
        return;
    }
    if (s_state.in_modal || s_state.pending_op != SP_PEND_NONE) return;

    if (cmd_id == SP_CMD_CLOSE_DOC) {
        int aidx = sp_shell_active_doc_idx_mac();
        if (aidx >= 0 && may_close_doc(NULL, (uint32_t)aidx, 1)) {
            if (dw) {
                uint32_t close_h = dw->is_engine_doc ? dw->engine_handle : 0u;
                dw->is_engine_doc = 0;
                dw->engine_handle = 0;
                dw->crop.active = 0;
                sp_docwin_reset_tiles(dw);
                if (close_h != 0u) {
                    clear_adj_kinds_for_doc(close_h);
                    queue_doc_close(close_h);
                }
            }
            reset_active_path_state();
            if (s_pending_add_adj_slot == aidx) {
                s_pending_add_adj_kind = -1;
                s_pending_add_adj_slot = -1;
                s_pending_add_adj_handle = 0u;
            }
            clear_exec_queue_for_slot(aidx);
            if (s_pending_op_valid && s_pending_op_slot == aidx) s_pending_op_valid = 0;
            if (s_pending_preview_clear && s_pending_preview_slot == aidx) s_pending_preview_clear = 0;
            if (s_pending_inspect_refresh && s_pending_inspect_slot == aidx) {
                s_pending_inspect_refresh = 0;
                s_pending_inspect_slot = -1;
                s_pending_inspect_handle = 0u;
            }
            if (s_pending_new_doc_slot == aidx) {
                s_pending_new_doc_name = 0;
                s_pending_new_doc_slot = -1;
                s_pending_new_doc_allocated = 0;
            }
            if (s_clear_ink_slot == aidx) {
                s_clear_ink_on_tile_idle = 0;
                s_clear_ink_slot = -1;
            }
            if (s_tile_doc_slot == aidx) {
                s_tile_doc_slot = -1;
                s_tile_doc_handle = 0u;
            }
            if (s_deferred_op == SP_DEF_SAVE && s_save_doc_slot == aidx) {
                s_deferred_op = SP_DEF_NONE;
                s_save_doc_slot = -1;
                s_save_doc_handle = 0u;
            }
            if (s_pending_promote_refresh && s_pending_promote_slot == aidx) {
                s_pending_promote_refresh = 0;
                s_pending_promote_slot = -1;
                s_pending_promote_handle = 0u;
            }
            s_pending_sel_refresh = 0;
            sp_state_init(&s_doc_states[aidx]);
            s_closing_doc_promote = 1;
            sp_shell_close_doc_slot_mac((uint32_t)aidx);
            s_closing_doc_promote = 0;
            if (sp_shell_active_doc_idx_mac() < 0) {
                s_cur_state->doc_loaded = 0;
                s_cur_state->layer_count = 0u;
                s_cur_state->history_len = 0u;
                s_cur_state->dirty = 0;
                sp_state_set_status(s_cur_state, "No document open.");
                rebuild_menus_from_schema();
                sp_layers_ui_sync_mac(s_cur_state);
                sp_layers_ui_refresh_mac();
                sp_shell_sync_menus_mac();
                sp_shell_refresh_all_mac();
            }
        }
        return;
    }
    if (cmd_id == SP_CMD_NEW_DOC) {
        sp_studios_newdoc_init(&s_nd_model);
        memcpy(s_nd_model.bg_rgba, s_state.bg_rgba, 4u);
        if (sp_studios_ui_new_doc_mac(&s_nd_model, &s_state, &kStudiosCallbacks)) {
            int target_slot = sp_shell_active_doc_idx_mac();
            int allocated = 0;
            if (!dw || target_slot < 0 || dw->is_engine_doc) {
                const char *dtitle = s_nd_model.name[0] ? s_nd_model.name : "Untitled.pcraft";
                target_slot = sp_shell_open_doc_slot_mac(dtitle, &s_layout);
                if (target_slot < 0) {
                    sp_state_set_status(&s_state, "Max 4 open documents. Close one first.");
                    sp_shell_refresh_all_mac();
                    return;
                }
                sp_state_init(&s_doc_states[target_slot]);
                sp_shell_sync_palette_flags_mac(&s_doc_states[target_slot]);
                s_cur_state = &s_doc_states[target_slot];
                sp_shell_set_state_mac(s_cur_state);
                allocated = 1;
            }
            s_pending_new_doc_slot = target_slot;
            s_pending_new_doc_name = 1;
            s_pending_new_doc_allocated = allocated;
            {
                int n = sp_studios_fmt_new_doc(&s_nd_model, s_studio_json, sizeof(s_studio_json));
                if (n <= 0 || !submit_exec_json(s_studio_json, (uint32_t)n, "Creating document...")) {
                    if (n <= 0) {
                        sp_state_set_status(&s_state, "Could not encode new document request.");
                    }
                    if (allocated && target_slot >= 0) {
                        sp_shell_close_doc_slot_mac((uint32_t)target_slot);
                    }
                    s_pending_new_doc_name = 0;
                    s_pending_new_doc_slot = -1;
                    s_pending_new_doc_allocated = 0;
                    sp_shell_refresh_all_mac();
                }
            }
        }
        return;
    }
    if (cmd_id == SP_CMD_NEW_SAMPLE) {
        if (s_state.dirty && !may_close(NULL, 1)) return;
        s_state.closing = 0;
        if (dw) {
            uint32_t close_h = dw->is_engine_doc ? dw->engine_handle : 0u;
            dw->is_engine_doc = 0;
            dw->engine_handle = 0;
            dw->gw_has_pixels = 0;
            dw->crop.active = 0;
            sp_docwin_reset_tiles(dw);
            if (close_h != 0u) {
                clear_adj_kinds_for_doc(close_h);
                queue_doc_close(close_h);
            }
        }
        clear_exec_queue_for_slot(sp_shell_active_doc_idx_mac());
        s_state.dirty = 0;
        if (!dw || !promote_startup_placeholder_to_engine_doc()) {
            sp_state_load_demo_doc(&s_state, "SheepPhotoSample.pcraft", 512, 512);
        }
        sp_shell_refresh_all_mac();
        return;
    }
    if (cmd_id == SP_CMD_OPEN) { run_open_dialog(); return; }
    if (cmd_id == SP_CMD_SAVE_COPY) { run_save_or_export_dialog(SP_STREAM_KIND_SAVE_PCRAFT, "-copy.pcraft", NULL); return; }
    if (cmd_id == SP_CMD_EXPORT_STUDIO) {
        sp_studios_export_init(&s_ex_model);
        if (sp_studios_ui_export_mac(&s_ex_model, &s_state, &kStudiosCallbacks)) {
            uint32_t kind = sp_studios_export_stream_kind(s_ex_model.fmt);
            char suffix[16];
            char meta[128];
            snprintf(suffix, sizeof(suffix), ".%s", sp_studios_export_ext(s_ex_model.fmt));
            if (sp_studios_fmt_export_meta(&s_ex_model, meta, sizeof(meta)) > 0) {
                run_save_or_export_dialog(kind, suffix, meta);
            } else {
                run_save_or_export_dialog(kind, suffix, NULL);
            }
        }
        sp_shell_refresh_all_mac();
        return;
    }
    if (cmd_id == SP_CMD_EXPORT_PNG)  { run_export_with_dialog(SP_STREAM_KIND_EXPORT_PNG, ".png"); return; }
    if (cmd_id == SP_CMD_EXPORT_JPEG) { run_export_with_dialog(SP_STREAM_KIND_EXPORT_JPEG, ".jpg"); return; }
    if (cmd_id == SP_CMD_EXPORT_TIFF) { run_export_with_dialog(SP_STREAM_KIND_EXPORT_TIFF, ".tif"); return; }
    if (cmd_id == SP_CMD_EXPORT_WEBP) { run_export_with_dialog(SP_STREAM_KIND_EXPORT_WEBP, ".webp"); return; }
    if (cmd_id == SP_CMD_EXPORT_PSD)  { run_export_with_dialog(SP_STREAM_KIND_EXPORT_PSD, ".psd"); return; }
    if (cmd_id == SP_CMD_RECOVER)     { run_recovery_check(); sp_shell_refresh_all_mac(); return; }
    if (cmd_id == SP_CMD_RECONNECT)   { start_hybrid_connect_ex(0); return; }

    /* Schema-driven adjustments, filters, and filter gallery commands. */
    if (cmd_id >= SP_CMD_SCHEMA_BASE) {
        open_schema_dialog(cmd_id - SP_CMD_SCHEMA_BASE);
        return;
    }
    if (cmd_id == SP_CMD_LAST_FILTER) {
        if (s_last_filter_idx >= 0) open_schema_dialog(s_last_filter_idx);
        return;
    }

    /* Direct document/layer/select OP_EXEC commands. */
    if (cmd_id == SP_CMD_DOC_ROTATE_90CW)  { if (submit_simple_exec("document.rotate90CW", "{}", "Rotating 90 CW...") && s_state.has_selection) s_pending_sel_refresh = 1; return; }
    if (cmd_id == SP_CMD_DOC_ROTATE_90CCW) { if (submit_simple_exec("document.rotate90CCW", "{}", "Rotating 90 CCW...") && s_state.has_selection) s_pending_sel_refresh = 1; return; }
    if (cmd_id == SP_CMD_DOC_ROTATE_180)   { if (submit_simple_exec("document.rotate180", "{}", "Rotating 180...") && s_state.has_selection) s_pending_sel_refresh = 1; return; }
    if (cmd_id == SP_CMD_DOC_FLIP_H)       { if (submit_simple_exec("document.flipH", "{}", "Flipping horizontal...") && s_state.has_selection) s_pending_sel_refresh = 1; return; }
    if (cmd_id == SP_CMD_DOC_FLIP_V)       { if (submit_simple_exec("document.flipV", "{}", "Flipping vertical...") && s_state.has_selection) s_pending_sel_refresh = 1; return; }
    if (cmd_id == SP_CMD_DOC_RESIZE) {
        sp_imgsize_init(&s_is_model, (int)s_state.doc_w, (int)s_state.doc_h);
        if (sp_studios_ui_image_size_mac(&s_is_model, &s_state, &kStudiosCallbacks)) {
            int n = sp_studios_fmt_image_size(&s_is_model, s_studio_json, sizeof(s_studio_json));
            if (n > 0 && submit_exec_json(s_studio_json, (uint32_t)n, "Resizing image...") &&
                s_state.has_selection) {
                s_pending_sel_refresh = 1;
            }
        }
        sp_shell_refresh_all_mac();
        return;
    }
    if (cmd_id == SP_CMD_DOC_CANVAS_SIZE)  { if (open_schema_dialog(sp_schema_find_cmd(&s_schema, "document.canvasSize")) && s_state.has_selection) s_pending_sel_refresh = 1; return; }
    if (cmd_id == SP_CMD_DOC_CROP)         { if (open_schema_dialog(sp_schema_find_cmd(&s_schema, "document.crop")) && s_state.has_selection) s_pending_sel_refresh = 1; return; }
    if (cmd_id == SP_CMD_DOC_HISTOGRAM)    { submit_simple_exec("document.histogram", "{}", "Computing histogram..."); return; }
    if (cmd_id == SP_CMD_EDIT_CUT)         { if (submit_simple_exec("edit.cut", "{}", "Cutting...")) { if (s_state.has_selection) s_pending_sel_refresh = 1; mark_overlay_dirty(0); } return; }
    if (cmd_id == SP_CMD_EDIT_COPY)        { submit_simple_exec("edit.copy", "{}", "Copying..."); return; }
    if (cmd_id == SP_CMD_EDIT_COPY_MERGED) { submit_simple_exec("edit.copyMerged", "{}", "Copying merged..."); return; }
    if (cmd_id == SP_CMD_EDIT_PASTE)       { if (submit_simple_exec("edit.paste", "{}", "Pasting...")) mark_overlay_dirty(0); return; }
    if (cmd_id == SP_CMD_EDIT_CLEAR)       { if (submit_simple_exec("edit.clear", "{}", "Clearing...")) mark_overlay_dirty(0); return; }
    if (cmd_id == SP_CMD_EDIT_FILL) {
        uint64_t lid = (s_state.selected_layer < s_state.layer_count)
                           ? s_state.layers[s_state.selected_layer].id : 0u;
        if (dw && dw->is_engine_doc && s_state.selected_layer < s_state.layer_count &&
            sp_layer_is_non_raster(&s_state.layers[s_state.selected_layer])) {
            sp_state_set_status_notice(&s_state, "Select a raster layer to fill.", 180u);
            sp_docwin_inval_status_mac(dw);
            return;
        }
        sp_studios_fillstroke_init(&s_fs_model);
        s_fs_model.fill_opacity_pct = (s_state.brush_opacity > 0) ? s_state.brush_opacity : 100;
        if (sp_studios_ui_fill_mac(&s_fs_model, &s_state, &kStudiosCallbacks)) {
            int n = sp_studios_fmt_fill(&s_fs_model, s_state.fg_rgba, s_state.bg_rgba,
                                        lid, s_studio_json, sizeof(s_studio_json));
            if (n > 0 && submit_exec_json(s_studio_json, (uint32_t)n, "Filling...")) {
                mark_overlay_dirty(0);
            }
        }
        sp_shell_refresh_all_mac();
        return;
    }
    if (cmd_id == SP_CMD_EDIT_STROKE) {
        uint64_t lid = (s_state.selected_layer < s_state.layer_count)
                           ? s_state.layers[s_state.selected_layer].id : 0u;
        if (dw && dw->is_engine_doc && s_state.selected_layer < s_state.layer_count &&
            sp_layer_is_non_raster(&s_state.layers[s_state.selected_layer])) {
            sp_state_set_status_notice(&s_state, "Select a raster layer to stroke.", 180u);
            sp_docwin_inval_status_mac(dw);
            return;
        }
        sp_studios_fillstroke_init(&s_fs_model);
        memcpy(s_fs_model.stroke_rgba, s_state.fg_rgba, 4u);
        s_fs_model.stroke_opacity_pct = (s_state.brush_opacity > 0) ? s_state.brush_opacity : 100;
        if (sp_studios_ui_stroke_mac(&s_fs_model, &s_state, &kStudiosCallbacks)) {
            int n = sp_studios_fmt_stroke(&s_fs_model, lid, s_studio_json, sizeof(s_studio_json));
            if (n > 0 && submit_exec_json(s_studio_json, (uint32_t)n, "Stroking...")) {
                mark_overlay_dirty(0);
            }
        }
        sp_shell_refresh_all_mac();
        return;
    }
    if (cmd_id == SP_CMD_EDIT_FREE_TRANSFORM) {
        uint64_t lid = (s_state.selected_layer < s_state.layer_count)
                           ? s_state.layers[s_state.selected_layer].id : 0u;
        int n;
        if (!dw || !dw->is_engine_doc || !s_state.doc_loaded) return;
        if (s_state.transform_active) {
            sp_state_set_status_notice(&s_state, "Free Transform active: Return commits, Esc cancels.", 180u);
            sp_docwin_inval_status_mac(dw);
            return;
        }
        n = sp_wire_fmt_transform_begin(s_req_json, sizeof(s_req_json), lid);
        if (n > 0 && submit_exec_json(s_req_json, (uint32_t)n, "Free Transform...")) {
            sp_state_reset_transform(&s_state);
            s_state.transform_active = 1;
            s_tx_has_base = 0;
            s_overlay_tx_preview_pending = 0;
            mark_overlay_dirty(0);
            sp_state_set_status_notice(&s_state, "Free Transform: drag handles, Return commits, Esc cancels.", 240u);
            sp_docwin_inval_status_mac(dw);
        }
        return;
    }
    if (cmd_id == SP_CMD_LAYER_STYLES) {
        uint64_t lid = (s_state.selected_layer < s_state.layer_count)
                           ? s_state.layers[s_state.selected_layer].id : 0u;
        sp_studios_effects_init(&s_fx_model);
        if (sp_studios_ui_layer_styles_mac(&s_fx_model, lid, &s_state, &kStudiosCallbacks)) {
            int n = sp_studios_fmt_set_effects(&s_fx_model, lid, s_studio_json, sizeof(s_studio_json));
            if (n > 0) {
                (void)studios_exec_cb(NULL, s_studio_json, (uint32_t)n, "Applying layer styles...");
                mark_overlay_dirty(0);
            }
        }
        sp_shell_refresh_all_mac();
        return;
    }
    if (cmd_id == SP_CMD_FILTER_LIQUIFY) {
        uint64_t lid = (s_state.selected_layer < s_state.layer_count)
                           ? s_state.layers[s_state.selected_layer].id : 0u;
        int liq_ok;
        sp_studios_liquify_init(&s_liq_model);
        liq_ok = sp_studios_ui_liquify_mac(&s_liq_model, lid,
                                           s_minimap_gw, s_minimap_w, s_minimap_h,
                                           &s_state, &kStudiosCallbacks);
        if (liq_ok) {
            if (s_engine_phase != SP_EP_READY) {
                (void)studios_wait_idle_cb(NULL, 300u);
            }
            sp_layers_ui_sync_mac(&s_state);
            sp_layers_ui_refresh_mac();
            pump_updates_once();
        }
        mark_overlay_dirty(0);
        sp_shell_refresh_all_mac();
        return;
    }
    if (cmd_id == SP_CMD_LAYER_RASTERIZE || cmd_id == SP_CMD_TYPE_RASTERIZE) {
        submit_simple_exec("layer.rasterize", "{}", "Rasterizing layer...");
        return;
    }
    if (cmd_id == SP_CMD_TYPE_NEW_LAYER) {
        open_text_dialog(0, (float)(s_state.doc_w / 2u), (float)(s_state.doc_h / 2u));
        return;
    }
    if (cmd_id == SP_CMD_TYPE_EDIT_LAYER) {
        open_text_dialog(1, 0.0f, 0.0f);
        return;
    }
    if (cmd_id == SP_CMD_VIEW_GUIDE_NEW) {
        double pos = (s_state.doc_h > 0u) ? (double)(s_state.doc_h / 2u) : 100.0;
        int n = sp_wire_fmt_guide_add(s_req_json, sizeof(s_req_json), "h", pos);
        if (n > 0 && submit_exec_json(s_req_json, (uint32_t)n, "Adding guide...")) {
            s_state.guides_visible = 1;
            s_state.guide_count++;
            mark_overlay_dirty(0);
        }
        return;
    }
    if (cmd_id == SP_CMD_VIEW_GUIDE_CLEAR) {
        int n = sp_wire_fmt_guide_clear(s_req_json, sizeof(s_req_json));
        if (n > 0 && submit_exec_json(s_req_json, (uint32_t)n, "Clearing guides...")) {
            s_state.guide_count = 0u;
            s_overlay.guide_count = 0u;
            mark_overlay_dirty(0);
            if (dw) sp_docwin_inval_canvas_mac(dw);
        }
        return;
    }
    if (cmd_id == SP_CMD_VIEW_GRID) {
        int step = (s_state.grid_step > 0) ? s_state.grid_step : 32;
        int subdiv = (s_state.grid_subdiv > 0) ? s_state.grid_subdiv : 4;
        int n;
        s_state.grid_visible = !s_state.grid_visible;
        s_overlay.grid.present = 1u;
        s_overlay.grid.enabled = (uint8_t)(s_state.grid_visible ? 1u : 0u);
        if (dw && dw->is_engine_doc) {
            n = sp_wire_fmt_grid_set(s_req_json, sizeof(s_req_json),
                                     s_state.grid_visible,
                                     (double)step, (double)step, subdiv);
            if (n > 0) (void)submit_exec_json(s_req_json, (uint32_t)n,
                                              s_state.grid_visible ? "Showing grid..." : "Hiding grid...");
            mark_overlay_dirty(0);
            sp_docwin_inval_canvas_mac(dw);
        }
        sp_state_set_status_notice(&s_state, s_state.grid_visible ? "Grid shown." : "Grid hidden.", 90u);
        sp_shell_refresh_all_mac();
        return;
    }
    if (cmd_id == SP_CMD_VIEW_GUIDES) {
        s_state.guides_visible = !s_state.guides_visible;
        if (!s_state.guides_visible) {
            s_overlay.guide_count = 0u;
        } else {
            mark_overlay_dirty(0);
        }
        if (dw) sp_docwin_inval_canvas_mac(dw);
        sp_state_set_status_notice(&s_state, s_state.guides_visible ? "Guides shown." : "Guides hidden.", 90u);
        sp_shell_refresh_all_mac();
        return;
    }
    if (cmd_id == SP_CMD_VIEW_SNAP) {
        s_state.snap_enabled = !s_state.snap_enabled;
        s_gesture.snap_enabled = (uint8_t)(s_state.snap_enabled ? 1u : 0u);
        sp_state_set_status_notice(&s_state, s_state.snap_enabled ? "Snap enabled." : "Snap disabled.", 90u);
        sp_shell_refresh_all_mac();
        return;
    }
    {
        int akind = adj_kind_for_cmd(cmd_id);
        if (akind >= 0) {
            int n = sp_m10_fmt_add_adjustment((SpAdjLayerKind)akind, NULL,
                                              s_studio_json, sizeof(s_studio_json));
            if (n > 0 && submit_exec_json(s_studio_json, (uint32_t)n, "Adding adjustment layer...")) {
                s_pending_add_adj_kind = akind;
                s_pending_add_adj_slot = sp_shell_active_doc_idx_mac();
                s_pending_add_adj_handle = (dw && dw->is_engine_doc) ? dw->engine_handle : 0u;
                mark_overlay_dirty(0);
            } else {
                sp_state_set_status_notice(&s_state, "Adjustment layer failed.", 180u);
                if (dw) sp_docwin_inval_status_mac(dw);
            }
            return;
        }
    }
    if (cmd_id == SP_CMD_LAYER_EDIT_ADJ) {
        open_edit_adjustment_dialog();
        return;
    }
    if (cmd_id == SP_CMD_PATH_FILL) {
        uint64_t lid = (s_state.selected_layer < s_state.layer_count)
                           ? s_state.layers[s_state.selected_layer].id : 0u;
        int n;
        if (dw && dw->is_engine_doc && s_state.selected_layer < s_state.layer_count &&
            sp_layer_is_non_raster(&s_state.layers[s_state.selected_layer])) {
            sp_state_set_status_notice(&s_state, "Select a raster layer to fill path.", 180u);
            sp_docwin_inval_status_mac(dw);
            return;
        }
        n = sp_m10_fmt_path_fill_stroke(1, s_state.fg_rgba, 0, s_state.fg_rgba,
                                        2.0, s_state.brush_opacity > 0 ? s_state.brush_opacity : 100,
                                        lid, s_studio_json, sizeof(s_studio_json));
        if (n > 0) (void)submit_exec_json(s_studio_json, (uint32_t)n, "Filling path...");
        return;
    }
    if (cmd_id == SP_CMD_PATH_STROKE) {
        uint64_t lid = (s_state.selected_layer < s_state.layer_count)
                           ? s_state.layers[s_state.selected_layer].id : 0u;
        int n;
        if (dw && dw->is_engine_doc && s_state.selected_layer < s_state.layer_count &&
            sp_layer_is_non_raster(&s_state.layers[s_state.selected_layer])) {
            sp_state_set_status_notice(&s_state, "Select a raster layer to stroke path.", 180u);
            sp_docwin_inval_status_mac(dw);
            return;
        }
        n = sp_m10_fmt_path_fill_stroke(0, s_state.fg_rgba, 1, s_state.fg_rgba,
                                        (double)(s_state.brush_size > 0 ? s_state.brush_size : 2),
                                        s_state.brush_opacity > 0 ? s_state.brush_opacity : 100,
                                        lid, s_studio_json, sizeof(s_studio_json));
        if (n > 0) (void)submit_exec_json(s_studio_json, (uint32_t)n, "Stroking path...");
        return;
    }
    if (cmd_id == SP_CMD_PATH_TO_SELECTION) {
        int n = sp_m10_fmt_path_to_selection("replace", s_studio_json, sizeof(s_studio_json));
        if (n > 0 && submit_exec_json(s_studio_json, (uint32_t)n, "Path to selection...")) {
            s_pending_sel_refresh = 1;
        }
        return;
    }
    if (cmd_id == SP_CMD_PATH_CLEAR) {
        sp_m10_path_clear(&s_path);
        s_active_path_knot = -1;
        s_active_path_handle = -1;
        sync_bezier_from_path(dw);
        if (dw && dw->is_engine_doc) {
            (void)commit_path_to_engine(dw, "Clearing path...");
            sp_docwin_inval_canvas_mac(dw);
        }
        sp_layers_ui_refresh_mac();
        return;
    }
    if (cmd_id == SP_CMD_ACTION_REC) {
        int n;
        if (!dw || !dw->is_engine_doc || s_engine_phase != SP_EP_READY) {
            sp_state_set_status_notice(&s_state, "Engine busy; try again.", 180u);
            if (dw) sp_docwin_inval_status_mac(dw);
            return;
        }
        n = sp_m10_fmt_action_record_start(0, s_req_json, sizeof(s_req_json));
        if (n > 0 && submit_exec_json_or_queue(s_req_json, (uint32_t)n,
                                               "Starting action record...", 0) &&
            s_engine_phase != SP_EP_READY) {
            s_pending_action_op = 1;
            s_pending_action_slot = sp_shell_active_doc_idx_mac();
            s_pending_action_handle = dw->engine_handle;
        } else {
            sp_state_set_status_notice(&s_state, "Engine busy; try again.", 180u);
            if (dw) sp_docwin_inval_status_mac(dw);
        }
        return;
    }
    if (cmd_id == SP_CMD_ACTION_STOP) {
        int n;
        if (!dw || !dw->is_engine_doc || s_engine_phase != SP_EP_READY) {
            sp_state_set_status_notice(&s_state, "Engine busy; try again.", 180u);
            if (dw) sp_docwin_inval_status_mac(dw);
            return;
        }
        n = sp_m10_fmt_action_record_stop(s_req_json, sizeof(s_req_json));
        if (n > 0 && submit_exec_json_or_queue(s_req_json, (uint32_t)n,
                                               "Stopping action record...", 0) &&
            s_engine_phase != SP_EP_READY) {
            s_pending_action_op = 2;
            s_pending_action_slot = sp_shell_active_doc_idx_mac();
            s_pending_action_handle = dw->engine_handle;
        } else {
            sp_state_set_status_notice(&s_state, "Engine busy; try again.", 180u);
            if (dw) sp_docwin_inval_status_mac(dw);
        }
        return;
    }
    if (cmd_id == SP_CMD_ACTION_PLAY) {
        int n;
        if (s_actions.step_count <= 0) {
            sp_state_set_status_notice(&s_state, "No recorded action steps.", 180u);
            if (dw) sp_docwin_inval_status_mac(dw);
            return;
        }
        if (!dw || !dw->is_engine_doc || s_engine_phase != SP_EP_READY) {
            sp_state_set_status_notice(&s_state, "Engine busy; try again.", 180u);
            if (dw) sp_docwin_inval_status_mac(dw);
            return;
        }
        n = sp_m10_fmt_action_play(&s_actions, s_action_json, sizeof(s_action_json));
        if (n > 0 && (uint32_t)n < SH_MAX_CHUNK) {
            if (!submit_exec_json_or_queue(s_action_json, (uint32_t)n, "Playing action...", 0)) {
                sp_state_set_status_notice(&s_state, "Engine busy; try again.", 180u);
                if (dw) sp_docwin_inval_status_mac(dw);
            }
        } else {
            sp_state_set_status_notice(&s_state, "Action play rejected or too large.", 180u);
            if (dw) sp_docwin_inval_status_mac(dw);
        }
        return;
    }
    if (cmd_id == SP_CMD_ACTION_DEL) {
        if (s_action_ui.selected_idx >= 0 && s_action_ui.selected_idx < s_actions.step_count) {
            (void)sp_m10_actions_delete_step(&s_actions, s_action_ui.selected_idx);
            sync_action_ui_from_model();
            sp_layers_ui_refresh_mac();
        }
        return;
    }
    if (cmd_id == SP_CMD_ACTION_CLEAR) {
        sp_m10_actions_clear(&s_actions);
        sync_action_ui_from_model();
        sp_layers_ui_refresh_mac();
        return;
    }
    if (cmd_id == SP_CMD_LAYER_EDIT_TEXT)  { open_text_dialog(1, 0.0f, 0.0f); return; }
    if (cmd_id == SP_CMD_LAYER_NEW)        { submit_simple_exec("layer.new", "{\"name\":\"Layer\"}", "New layer..."); return; }
    if (cmd_id == SP_CMD_LAYER_NEW_GROUP)  { submit_simple_exec("layer.newGroup", "{\"name\":\"Group\"}", "New group..."); return; }
    if (cmd_id == SP_CMD_LAYER_DUPLICATE)  { submit_simple_exec("layer.duplicate", "{}", "Duplicating layer..."); return; }
    if (cmd_id == SP_CMD_LAYER_DELETE)     { submit_simple_exec("layer.delete", "{}", "Deleting layer..."); return; }
    if (cmd_id == SP_CMD_LAYER_MERGE_DOWN) { submit_simple_exec("layer.mergeDown", "{}", "Merging down..."); return; }
    if (cmd_id == SP_CMD_LAYER_FLATTEN)    { submit_simple_exec("layer.flatten", "{}", "Flattening image..."); return; }
    if (cmd_id == SP_CMD_LAYER_MASK_ADD)   { submit_simple_exec("layer.maskAdd", "{\"reveal\":true}", "Adding mask..."); return; }
    if (cmd_id == SP_CMD_LAYER_MASK_SEL)   { submit_simple_exec("layer.maskAdd", "{\"from_selection\":true}", "Mask from selection..."); return; }
    if (cmd_id == SP_CMD_LAYER_MASK_TOGGLE){ submit_simple_exec("layer.maskToggle", "{}", "Toggling mask..."); return; }
    if (cmd_id == SP_CMD_LAYER_MASK_INVERT){ submit_simple_exec("layer.maskInvert", "{}", "Inverting mask..."); return; }
    if (cmd_id == SP_CMD_LAYER_MASK_DELETE){ submit_simple_exec("layer.maskDelete", "{}", "Deleting mask..."); return; }
    if (cmd_id == SP_CMD_LAYER_RENAME) {
        const SpSchemaCmd *cmd = sp_dialog_builtin_rename_cmd(&s_scratch_schema);
        SpDialogModel dm;
        char ejson[256];
        if (cmd && sp_dialog_model_init(&dm, &s_scratch_schema, cmd,
                                        qd.screenBits.bounds.right, qd.screenBits.bounds.bottom) &&
            sp_dialog_run_modal(&dm, &s_state, &kDlgCallbacks)) {
            int n = sp_dialog_encode_exec_json(&dm, ejson, sizeof(ejson), NULL);
            if (n > 0) submit_exec_json(ejson, (uint32_t)n, "Renaming layer...");
        }
        return;
    }
    if (cmd_id == SP_CMD_LAYER_MOVE_UP || cmd_id == SP_CMD_LAYER_MOVE_DOWN) {
        uint32_t target = 0u;
        if (sp_layer_sibling_reorder_target(&s_state, (cmd_id == SP_CMD_LAYER_MOVE_UP), &target)) {
            char idbuf[24], tbuf[24], pbuf[96];
            sp_fmt_u64(idbuf, s_state.layers[s_state.selected_layer].id);
            sp_fmt_u64(tbuf, (uint64_t)target);
            snprintf(pbuf, sizeof(pbuf), "{\"layer_id\":%s,\"to_index\":%s}", idbuf, tbuf);
            submit_simple_exec("layer.reorder", pbuf, "Reordering layer...");
        } else {
            sp_state_set_status(&s_state, "Cannot reorder past group boundary.");
            if (dw) sp_docwin_inval_status_mac(dw);
        }
        return;
    }
    if (cmd_id == SP_CMD_SELECT_ALL)    { if (submit_simple_exec("select.all", "{}", "Select All")) s_pending_sel_refresh = 1; return; }
    if (cmd_id == SP_CMD_SELECT_NONE)   { if (submit_simple_exec("select.none", "{}", "Deselect")) s_pending_sel_refresh = 1; return; }
    if (cmd_id == SP_CMD_SELECT_INVERT) { if (submit_simple_exec("select.invert", "{}", "Inverse")) s_pending_sel_refresh = 1; return; }
    if (cmd_id == SP_CMD_SELECT_FEATHER){ if (open_schema_dialog(sp_schema_find_cmd(&s_schema, "select.feather"))) s_pending_sel_refresh = 1; return; }
    if (cmd_id == SP_CMD_SELECT_EXPAND) { if (open_schema_dialog(sp_schema_find_cmd(&s_schema, "select.expand"))) s_pending_sel_refresh = 1; return; }
    if (cmd_id == SP_CMD_SELECT_CONTRACT){ if (open_schema_dialog(sp_schema_find_cmd(&s_schema, "select.contract"))) s_pending_sel_refresh = 1; return; }
    if (cmd_id >= SP_CMD_BLEND_MODE_BASE && cmd_id < SP_CMD_BLEND_MODE_BASE + (int)SP_BLEND_MODE_COUNT) {
        char pbuf[96];
        const char *bk = sp_blend_mode_key((uint32_t)(cmd_id - SP_CMD_BLEND_MODE_BASE));
        if (s_state.selected_layer < s_state.layer_count &&
            strcmp(s_state.layers[s_state.selected_layer].blend_mode, bk) == 0) {
            return;
        }
        snprintf(pbuf, sizeof(pbuf), "{\"blend_mode\":\"%s\"}", bk);
        submit_simple_exec("layer.setBlendMode", pbuf, "Blend Mode...");
        return;
    }

    if (cmd_id == SP_CMD_ZOOM_FIT && dw) {
        int fz = sp_docwin_fit_zoom_pct(s_state.doc_w, s_state.doc_h, dw->canvas_w, dw->canvas_h);
        (void)sp_state_set_zoom(&s_state, fz);
        dw->zoom_pct = fz;
        dw->scroll_x = 0; dw->scroll_y = 0;
        sp_docwin_sync_scrollbars_mac(dw, &s_state);
        send_view_scale(dw);
        queue_all_visible(dw);
        sp_shell_refresh_all_mac();
        return;
    }

    if (dw && dw->is_engine_doc && (cmd_id == SP_CMD_UNDO || cmd_id == SP_CMD_REDO)) {
        if (cmd_id == SP_CMD_UNDO && s_state.undo_depth > 0u) {
            s_pending_sel_refresh = 1;
            s_pending_inspect_refresh = 1;
            s_pending_inspect_slot = sp_shell_active_doc_idx_mac();
            s_pending_inspect_handle = dw->engine_handle;
            submit_op(SP_OP_UNDO, NULL, 0, "Undo...", 1);
        } else if (cmd_id == SP_CMD_REDO && s_state.redo_depth > 0u) {
            s_pending_sel_refresh = 1;
            s_pending_inspect_refresh = 1;
            s_pending_inspect_slot = sp_shell_active_doc_idx_mac();
            s_pending_inspect_handle = dw->engine_handle;
            submit_op(SP_OP_REDO, NULL, 0, "Redo...", 1);
        }
        sp_shell_refresh_all_mac();
        return;
    }

    {
        uint32_t prev_rev = s_state.doc_rev;
        if (sp_state_dispatch(&s_state, cmd_id)) {
            sp_tools_ui_note_tool_mac(s_state.active_tool);
            if ((cmd_id == SP_CMD_ZOOM_IN || cmd_id == SP_CMD_ZOOM_OUT ||
                 cmd_id == SP_CMD_ZOOM_ACTUAL ||
                 (cmd_id >= SP_CMD_ZOOM_PRESET_BASE && cmd_id < SP_CMD_ZOOM_PRESET_BASE + 10)) && dw) {
                dw->zoom_pct = s_state.zoom_pct;
                sp_docwin_sync_scrollbars_mac(dw, &s_state);
                send_view_scale(dw);
                queue_all_visible(dw);
            } else if (dw && dw->is_engine_doc && s_state.doc_rev != prev_rev) {
                if (s_state.selected_layer < s_state.layer_count) {
                    const SpLayer *ly = &s_state.layers[s_state.selected_layer];
                    if (cmd_id == SP_CMD_LAYER_TOGGLE_VIS) {
                        int n = sp_wire_fmt_set_visible(s_req_json, sizeof(s_req_json), ly->id, ly->visible);
                        if (n > 0) {
                            s_pending_inspect_refresh = 1;
                            s_pending_inspect_slot = sp_shell_active_doc_idx_mac();
                            s_pending_inspect_handle = dw->engine_handle;
                            submit_op(SP_OP_SET_LAYER_VISIBLE, s_req_json, (uint32_t)n, "Visibility...", 1);
                        }
                    } else if (cmd_id == SP_CMD_OPACITY_DEC10 || cmd_id == SP_CMD_OPACITY_INC10 ||
                               cmd_id == SP_CMD_OPACITY_DEC1 || cmd_id == SP_CMD_OPACITY_INC1 ||
                               cmd_id == SP_CMD_OPACITY_10 || cmd_id == SP_CMD_OPACITY_25 ||
                               cmd_id == SP_CMD_OPACITY_50 || cmd_id == SP_CMD_OPACITY_73 ||
                               cmd_id == SP_CMD_OPACITY_75 || cmd_id == SP_CMD_OPACITY_100 ||
                               (cmd_id >= SP_CMD_OPACITY_20 && cmd_id <= SP_CMD_OPACITY_90)) {
                        int n = sp_wire_fmt_set_opacity(s_req_json, sizeof(s_req_json), ly->id, ly->opacity_pct);
                        if (n > 0) {
                            s_pending_inspect_refresh = 1;
                            s_pending_inspect_slot = sp_shell_active_doc_idx_mac();
                            s_pending_inspect_handle = dw->engine_handle;
                            submit_op(SP_OP_SET_LAYER_OPACITY, s_req_json, (uint32_t)n, "Opacity...", 1);
                        }
                    }
                }
            }
        }
        sp_shell_refresh_all_mac();
    }
}

/* --- Layers / History Palette Callbacks --- */

static void flush_pending_opacity(void)
{
    char idbuf[24], obuf[24];
    int n;
    SpDocWindow *odw;
    if (!s_pending_op_valid || s_engine_phase != SP_EP_READY) return;
    odw = resolve_live_slot(s_pending_op_slot, s_pending_op_doc_handle, NULL);
    s_pending_op_valid = 0;
    if (!odw) return;
    sp_fmt_u64(idbuf, s_pending_op_layer_id);
    sp_fmt_fixed(obuf, (double)s_pending_op_pct / 100.0, 2);
    n = snprintf(s_req_json, sizeof(s_req_json),
                 "{\"cmd\":\"layer.setOpacity\",\"params\":{\"layer_id\":%s,\"opacity\":%s},\"coalesce\":\"opacity\"}",
                 idbuf, obuf);
    if (n > 0 && (size_t)n < sizeof(s_req_json)) {
        submit_op_for_slot(s_pending_op_slot, SP_OP_EXEC, s_req_json, (uint32_t)n,
                           s_pending_op_final ? "Opacity..." : NULL,
                           s_pending_op_final ? 1 : 0);
    }
}

static void on_layer_opacity_cb(void *user, uint64_t layer_id, int pct, int is_final)
{
    int aidx = sp_shell_active_doc_idx_mac();
    SpDocWindow *adw = (aidx >= 0) ? resolve_live_slot(aidx, 0u, NULL) : NULL;
    (void)user;
    if (s_state.selected_layer < s_state.layer_count) {
        s_state.layers[s_state.selected_layer].opacity_pct = (uint8_t)pct;
    }
    /* Buffer latest value bound to active doc slot/handle so mouse-up is never dropped. */
    if (!adw || !adw->is_engine_doc) return;
    s_pending_op_valid = 1;
    s_pending_op_slot = aidx;
    s_pending_op_doc_handle = adw->engine_handle;
    s_pending_op_layer_id = layer_id;
    s_pending_op_pct = pct;
    s_pending_op_final = is_final ? 1 : 0;
    if (s_engine_phase == SP_EP_READY) {
        flush_pending_opacity();
    }
    sp_layers_ui_refresh_mac();
}

static void on_layer_blend_cb(void *user, uint64_t layer_id, const char *blend_key)
{
    char idbuf[24];
    char prev_blend[SP_BLEND_NAME_MAX];
    int has_prev = 0;
    int n;
    (void)user;
    if (!blend_key || !blend_key[0]) return;
    if (s_state.selected_layer < s_state.layer_count) {
        if (strcmp(s_state.layers[s_state.selected_layer].blend_mode, blend_key) == 0) {
            return;
        }
        snprintf(prev_blend, sizeof(prev_blend), "%s", s_state.layers[s_state.selected_layer].blend_mode);
        has_prev = 1;
        snprintf(s_state.layers[s_state.selected_layer].blend_mode, SP_BLEND_NAME_MAX, "%s", blend_key);
    }
    sp_fmt_u64(idbuf, layer_id);
    n = snprintf(s_req_json, sizeof(s_req_json),
                 "{\"cmd\":\"layer.setBlendMode\",\"params\":{\"layer_id\":%s,\"blend_mode\":\"%s\"}}",
                 idbuf, blend_key);
    if (n <= 0 || (size_t)n >= sizeof(s_req_json) ||
        !submit_exec_json(s_req_json, (uint32_t)n, "Blend Mode...")) {
        if (has_prev && s_state.selected_layer < s_state.layer_count) {
            snprintf(s_state.layers[s_state.selected_layer].blend_mode, SP_BLEND_NAME_MAX, "%s", prev_blend);
        }
        sp_layers_ui_sync_mac(&s_state);
        sp_layers_ui_refresh_mac();
    }
}

static void on_layer_eye_cb(void *user, uint32_t layer_index)
{
    uint32_t prev_rev = s_state.doc_rev;
    (void)user;
    if (sp_state_set_layer_visible(&s_state, layer_index, !s_state.layers[layer_index].visible)) {
        SpDocWindow *dw = sp_shell_active_doc_mac();
        if (dw && dw->is_engine_doc && s_state.doc_rev != prev_rev) {
            const SpLayer *ly = &s_state.layers[layer_index];
            int n = sp_wire_fmt_set_visible(s_req_json, sizeof(s_req_json), ly->id, ly->visible);
            if (n > 0) submit_op(SP_OP_SET_LAYER_VISIBLE, s_req_json, (uint32_t)n, "Visibility...", 1);
        }
        sp_shell_refresh_all_mac();
    }
}

static void on_layer_reorder_cb(void *user, uint64_t layer_id, uint32_t to_index)
{
    char idbuf[24], tbuf[24], pbuf[96];
    (void)user;
    sp_fmt_u64(idbuf, layer_id);
    sp_fmt_u64(tbuf, (uint64_t)to_index);
    snprintf(pbuf, sizeof(pbuf), "{\"layer_id\":%s,\"to_index\":%s}", idbuf, tbuf);
    submit_simple_exec("layer.reorder", pbuf, "Reordering layer...");
}

static void on_layer_rename_cb(void *user, uint64_t layer_id, const char *new_name)
{
    char idbuf[24], pbuf[160];
    char clean[SP_LAYER_NAME_MAX];
    size_t i, j = 0u;
    (void)user;
    if (!new_name || !new_name[0]) return;
    /* Strip JSON quotes/backslashes/control chars and map high MacRoman bytes to valid UTF-8 ASCII fallback. */
    for (i = 0u; new_name[i] && j + 1u < sizeof(clean); ++i) {
        unsigned char c = (unsigned char)new_name[i];
        if (c < 0x20u || c == '"' || c == '\\') continue;
        clean[j++] = (c < 0x80u) ? (char)c : '?';
    }
    clean[j] = '\0';
    if (clean[0] == '\0') return;
    sp_fmt_u64(idbuf, layer_id);
    snprintf(pbuf, sizeof(pbuf), "{\"layer_id\":%s,\"name\":\"%s\"}", idbuf, clean);
    submit_simple_exec("layer.rename", pbuf, "Renaming layer...");
}

static void on_channel_solo_cb(void *user, const char *channel_key)
{
    char pbuf[64];
    (void)user;
    if (!channel_key || !channel_key[0]) return;
    snprintf(pbuf, sizeof(pbuf), "{\"channel\":\"%s\"}", channel_key);
    submit_simple_exec("channel.setSolo", pbuf, "Solo channel...");
}

static void on_history_jump_cb(void *user, uint32_t target_index)
{
    char ibuf[24], pbuf[48];
    (void)user;
    sp_fmt_u64(ibuf, (uint64_t)target_index);
    snprintf(pbuf, sizeof(pbuf), "{\"index\":%s}", ibuf);
    if (submit_simple_exec("history.jump", pbuf, "Jumping history...")) {
        s_pending_sel_refresh = 1;
    }
}

/* --- Canvas clicks (Speedup #3 lightweight drag preview + M1 tools) --- */

static const char *retouch_tool_cmd(SpTool t)
{
    switch (t) {
    case SP_TOOL_PENCIL:        return "paint.pencil";
    case SP_TOOL_CLONE_STAMP:   return "paint.cloneStamp";
    case SP_TOOL_SPOT_HEALING:  return "paint.spotHeal";
    case SP_TOOL_HEALING:       return "paint.heal";
    case SP_TOOL_DODGE:         return "paint.dodge";
    case SP_TOOL_BURN:          return "paint.burn";
    case SP_TOOL_SPONGE:        return "paint.sponge";
    case SP_TOOL_BLUR_BRUSH:    return "paint.blurBrush";
    case SP_TOOL_SHARPEN_BRUSH: return "paint.sharpenBrush";
    case SP_TOOL_SMUDGE:        return "paint.smudge";
    case SP_TOOL_BG_ERASER:     return "paint.bgErase";
    case SP_TOOL_COLOR_REPLACE: return "paint.colorReplace";
    default:                    return NULL;
    }
}

static void submit_polygon_lasso(SpDocWindow *dw)
{
    int simp[SP_MAX_LASSO_POINTS][2];
    int raw[SP_MAX_POLY_LASSO_PTS][2];
    uint32_t i, cnt = sp_state_poly_count(&s_state);
    size_t simp_cnt;
    if (cnt >= 3u) {
        if (cnt > SP_MAX_POLY_LASSO_PTS) cnt = SP_MAX_POLY_LASSO_PTS;
        for (i = 0; i < cnt; ++i) {
            raw[i][0] = (int)s_state.poly_pts[i][0];
            raw[i][1] = (int)s_state.poly_pts[i][1];
        }
        simp_cnt = sp_lasso_simplify(raw, (size_t)cnt, s_state.doc_w, s_state.doc_h,
                                     simp, SP_MAX_LASSO_POINTS);
        if (simp_cnt >= 3u) {
            int n = sp_wire_fmt_select_lasso(s_req_json, sizeof(s_req_json),
                                             simp, simp_cnt, s_state.marquee_anti_alias);
            if (n > 0 && submit_exec_json(s_req_json, (uint32_t)n, "Polygon Lasso...")) {
                s_pending_sel_refresh = 1;
            }
        }
    }
    sp_state_poly_reset(&s_state);
    shui_poly_reset(&s_gesture);
    if (dw) sp_docwin_inval_canvas_mac(dw);
    sp_tools_ui_refresh_mac(&s_state);
}

typedef struct {
    unsigned delay;
    int      saw_event;
    int      session_closed;
} SpPumpCtx;

static int pump_events(SpPumpCtx *pctx);

/* --- Live coalesced brush streaming over Hybrid 1.1 HostShmSurface --- */

typedef struct {
    uint32_t     target_req_id;
    uint32_t     doc_handle;
    int          done;
    int          ok;
    int          session_closed;
    uint16_t     err_code;
    SpDocWindow *dw;
} SpLiveStrokePumpCtx;

static void live_stroke_on_job_reply(void *user, uint32_t request_id, uint32_t doc_rev,
                                     const uint8_t *data, uint32_t byte_len)
{
    SpLiveStrokePumpCtx *ctx = (SpLiveStrokePumpCtx *)user;
    (void)data;
    (void)byte_len;
    if (!ctx || request_id != ctx->target_req_id) return;
    ctx->done = 1;
    ctx->ok = 1;
    if (ctx->dw) {
        sp_sync_broker_rev(&ctx->dw->engine_rev, ctx->doc_handle, doc_rev);
    }
}

static void live_stroke_on_job_error(void *user, uint32_t request_id,
                                     uint16_t err_code, uint32_t detail)
{
    SpLiveStrokePumpCtx *ctx = (SpLiveStrokePumpCtx *)user;
    (void)detail;
    if (!ctx || request_id != ctx->target_req_id) return;
    ctx->done = 1;
    ctx->ok = 0;
    ctx->err_code = err_code;
}

static void live_stroke_on_session_closed(void *user, uint16_t err_code)
{
    SpLiveStrokePumpCtx *ctx = (SpLiveStrokePumpCtx *)user;
    if (!ctx) return;
    ctx->done = 1;
    ctx->ok = 0;
    ctx->session_closed = 1;
    ctx->err_code = err_code;
}

static void union_view_rect(int *dst_valid, Rect *dst_r,
                            int x0, int y0, int x1, int y1)
{
    if (!dst_valid || !dst_r || x1 <= x0 || y1 <= y0) return;
    if (!*dst_valid) {
        SetRect(dst_r, (short)x0, (short)y0, (short)x1, (short)y1);
        *dst_valid = 1;
    } else {
        if (x0 < dst_r->left) dst_r->left = (short)x0;
        if (y0 < dst_r->top) dst_r->top = (short)y0;
        if (x1 > dst_r->right) dst_r->right = (short)x1;
        if (y1 > dst_r->bottom) dst_r->bottom = (short)y1;
    }
}

static void union_rect_ptr(int *dst_valid, Rect *dst_r, const Rect *src_r)
{
    if (!src_r) return;
    union_view_rect(dst_valid, dst_r, src_r->left, src_r->top, src_r->right, src_r->bottom);
}

static void qd_preview_rect_for_seg(const SpDocWindow *dw,
                                    int vx0, int vy0, int vx1, int vy1,
                                    int brush_size,
                                    int *dst_valid, Rect *dst_r)
{
    int vsz, pad, x0, y0, x1, y1;
    if (!dw || !dst_valid || !dst_r) return;
    vsz = sp_docwin_preview_view_diameter(brush_size, dw->zoom_pct);
    pad = (vsz / 2) + 6;
    x0 = (vx0 < vx1 ? vx0 : vx1) - pad;
    y0 = (vy0 < vy1 ? vy0 : vy1) - pad;
    x1 = (vx0 > vx1 ? vx0 : vx1) + pad + 1;
    y1 = (vy0 > vy1 ? vy0 : vy1) + pad + 1;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > dw->canvas_w) x1 = dw->canvas_w;
    if (y1 > dw->canvas_h) y1 = dw->canvas_h;
    union_view_rect(dst_valid, dst_r, x0, y0, x1, y1);
}

static int submit_live_paint_chunk(SpDocWindow *dw, const char *ckey, uint64_t layer_id,
                                   const uint8_t rgba[4], int is_eraser,
                                   const float (*pts)[3], size_t point_count,
                                   SpLiveStrokePumpCtx *out_ctx)
{
    const SheepHybridTransport *tr = SheepHybridMacTransport();
    uint32_t req_id = 0u;
    int len;

    if (!dw || !out_ctx || !dw->is_engine_doc || !use_shm_surface() ||
        !s_hybrid_online || !s_hybrid.open_ok || s_engine_phase != SP_EP_READY) {
        return 0;
    }
    len = sp_wire_fmt_live_paint_stroke(s_req_json, sizeof(s_req_json), ckey,
                                        layer_id, rgba,
                                        s_state.brush_size, s_state.brush_hardness,
                                        s_state.brush_opacity, s_state.brush_flow,
                                        is_eraser, pts, point_count);
    if (len <= 0 || (size_t)len > sizeof(s_hybrid.chunk_buf)) {
        sp_state_set_status_notice(&s_state, "Live stroke encode failed.", 180u);
        return 0;
    }
    memcpy(s_hybrid.chunk_buf, s_req_json, (size_t)len);
    if (!SheepHybridSubmit(&s_hybrid, tr, dw->engine_handle, dw->engine_rev,
                           SP_OP_EXEC, (uint32_t)(uintptr_t)s_hybrid.chunk_buf,
                           (uint32_t)len, &req_id)) {
        char emsg[SP_STATUS_MAX];
        format_hybrid_err(emsg, sizeof(emsg), "Live stroke failed", s_hybrid.last_err_code);
        sp_state_set_status(&s_state, emsg);
        return 0;
    }

    memset(out_ctx, 0, sizeof(*out_ctx));
    out_ctx->target_req_id = req_id;
    out_ctx->doc_handle = dw->engine_handle;
    out_ctx->dw = dw;
    return 1;
}

static int handle_live_stroke_exec_done(SpDocWindow *dw, const SpLiveStrokePumpCtx *ctx)
{
    const SheepHybridTransport *tr = SheepHybridMacTransport();
    if (!dw || !ctx) return 0;
    if (ctx->session_closed) {
        (void)invalidate_all_engine_handles();
        s_hybrid_online = 0;
        s_engine_phase = SP_EP_OFFLINE;
        sp_state_set_status(&s_state, "Engine error (SESSION_CLOSED); edits preserved.");
        return 0;
    }
    if (!ctx->done || !ctx->ok) {
        char emsg[SP_STATUS_MAX];
        if (!ctx->done) {
            (void)SheepHybridCancel(&s_hybrid, tr, ctx->target_req_id, NULL);
        }
        format_hybrid_err(emsg, sizeof(emsg),
                          ctx->done ? "Live stroke error" : "Live stroke timed out",
                          ctx->err_code);
        sp_state_set_status(&s_state, emsg);
        if (!ctx->done || ctx->err_code == SH_ERR_STALE_REV) {
            int slot = sp_shell_active_doc_idx_mac();
            if (slot >= 0 && dw->engine_handle != 0u &&
                (ctx->err_code != SH_ERR_STALE_REV || s_stale_rev_retries < 2)) {
                if (ctx->err_code == SH_ERR_STALE_REV) {
                    s_stale_rev_retries++;
                }
                s_pending_inspect_refresh = 1;
                s_pending_inspect_slot = slot;
                s_pending_inspect_handle = dw->engine_handle;
            } else if (ctx->err_code == SH_ERR_STALE_REV) {
                sp_state_set_status(&s_state,
                                    "Revision desync persisted; please reopen document.");
            }
        }
        return 0;
    }
    s_stale_rev_retries = 0;
    return 1;
}

static void on_canvas_click(void *user, Point local, unsigned modifiers)
{
    SpDocWindow *dw = sp_shell_active_doc_mac();
    int dx, dy;
    (void)user;
    if (!dw || !s_state.doc_loaded || s_state.in_modal) return;
    /* Do not silently drop a user click while a deferred background inspect is in flight. */
    if (s_engine_phase == SP_EP_SUBMIT_WAIT && s_active_edit_op == SP_OP_INSPECT &&
        s_hybrid_online && s_hybrid.open_ok) {
        uint32_t wait_start = (uint32_t)TickCount();
        uint32_t last_tick = wait_start - 1u;
        SpPumpCtx pctx;
        memset(&pctx, 0, sizeof(pctx));
        while (s_engine_phase == SP_EP_SUBMIT_WAIT && s_active_edit_op == SP_OP_INSPECT &&
               s_hybrid_online && (uint32_t)((uint32_t)TickCount() - wait_start) < 15u) {
            uint32_t now_t = (uint32_t)TickCount();
            if (now_t == last_tick) continue;
            last_tick = now_t;
            if (pump_events(&pctx) != 0) break;
        }
        dw = sp_shell_active_doc_mac();
        if (!dw || !s_state.doc_loaded || s_state.in_modal) return;
    }
    if (s_state.pending_op != SP_PEND_NONE) return;
    if (local.h < 0 || local.v < 0 || local.h >= dw->canvas_w || local.v >= dw->canvas_h) return;

    sp_docwin_view_to_doc(dw, local.h, local.v, &dx, &dy);

    /* Free Transform interactive handle drag (takes precedence while active). */
    if (s_state.transform_active && dw->is_engine_doc) {
        ShuiTransformBox start_tb = s_overlay.transform_box;
        double zoom = (dw->zoom_pct > 0) ? (double)dw->zoom_pct : 100.0;
        double scale = zoom / 100.0;
        int handle;
        if (!start_tb.present) {
            double dw_d = (double)(s_state.doc_w > 0u ? s_state.doc_w : 256u);
            double dh_d = (double)(s_state.doc_h > 0u ? s_state.doc_h : 256u);
            memset(&start_tb, 0, sizeof(start_tb));
            start_tb.present = 1u;
            start_tb.show_handles = 1u;
            start_tb.corners[0][0] = 0.0;  start_tb.corners[0][1] = 0.0;
            start_tb.corners[1][0] = dw_d; start_tb.corners[1][1] = 0.0;
            start_tb.corners[2][0] = dw_d; start_tb.corners[2][1] = dh_d;
            start_tb.corners[3][0] = 0.0;  start_tb.corners[3][1] = dh_d;
        }
        handle = shui_tbox_hit_test(&start_tb, (double)dx, (double)dy,
                                    8.0 / scale, 16.0 / scale);
        if (handle == SHUI_TBOX_HIT_NONE) handle = SHUI_TBOX_HIT_MOVE;
        {
            Point prev = local, cur = local;
            ShuiTransformDelta delta, base_d;
            ULONGINT last_send = (ULONGINT)TickCount();
            int prev_ox0, prev_oy0, prev_ox1, prev_oy1;
            int changed = 0;
            if (s_tx_has_base) {
                base_d = s_tx_base_delta;
            } else {
                base_d.dx = (double)s_state.tx_dx;
                base_d.dy = (double)s_state.tx_dy;
                base_d.sx = (double)(s_state.tx_sx_pct > 0 ? s_state.tx_sx_pct : 100) / 100.0;
                base_d.sy = (double)(s_state.tx_sy_pct > 0 ? s_state.tx_sy_pct : 100) / 100.0;
                base_d.angle_deg = (double)s_state.tx_angle_tenth_deg / 10.0;
            }
            memset(&delta, 0, sizeof(delta));
            delta.sx = 1.0; delta.sy = 1.0;
            sp_docwin_doc_to_view(dw, (int)start_tb.corners[0][0], (int)start_tb.corners[0][1],
                                  &prev_ox0, &prev_oy0);
            sp_docwin_doc_to_view(dw, (int)start_tb.corners[2][0], (int)start_tb.corners[2][1],
                                  &prev_ox1, &prev_oy1);
            sp_docwin_xor_rect_mac(dw, prev_ox0, prev_oy0, prev_ox1, prev_oy1);
            while (StillDown()) {
                GetMouse(&cur);
                cur.h = (short)(cur.h - dw->ruler_offset);
                cur.v = (short)(cur.v - dw->ruler_offset);
                if (cur.h != prev.h || cur.v != prev.v) {
                    int cdx, cdy;
                    sp_docwin_xor_rect_mac(dw, prev_ox0, prev_oy0, prev_ox1, prev_oy1);
                    sp_docwin_view_to_doc(dw, cur.h, cur.v, &cdx, &cdy);
                    snap_doc_point(dw, cdx, cdy, &cdx, &cdy);
                    if (shui_tbox_drag_update(&start_tb, handle, (double)dx, (double)dy,
                                              (double)cdx, (double)cdy, &delta)) {
                        double sx_tot = base_d.sx * delta.sx;
                        double sy_tot = base_d.sy * delta.sy;
                        double dx_tot = base_d.dx + delta.dx;
                        double dy_tot = base_d.dy + delta.dy;
                        double ang_tot = base_d.angle_deg + delta.angle_deg;
                        int cx0 = (int)(start_tb.corners[0][0] + delta.dx);
                        int cy0 = (int)(start_tb.corners[0][1] + delta.dy);
                        int cx1 = (int)(start_tb.corners[2][0] + delta.dx);
                        int cy1 = (int)(start_tb.corners[2][1] + delta.dy);
                        sp_docwin_doc_to_view(dw, cx0, cy0, &prev_ox0, &prev_oy0);
                        sp_docwin_doc_to_view(dw, cx1, cy1, &prev_ox1, &prev_oy1);
                        s_state.tx_dx = (int)dx_tot;
                        s_state.tx_dy = (int)dy_tot;
                        s_state.tx_sx_pct = (int)(sx_tot * 100.0);
                        s_state.tx_sy_pct = (int)(sy_tot * 100.0);
                        s_state.tx_angle_tenth_deg = (int)(ang_tot * 10.0);
                        s_tx_base_delta.dx = dx_tot;
                        s_tx_base_delta.dy = dy_tot;
                        s_tx_base_delta.sx = sx_tot;
                        s_tx_base_delta.sy = sy_tot;
                        s_tx_base_delta.angle_deg = ang_tot;
                        s_tx_has_base = 1;
                        changed = 1;
                        if (s_engine_phase == SP_EP_READY &&
                            (uint32_t)((ULONGINT)TickCount() - last_send) >= 9u) {
                            int n = sp_wire_fmt_transform_preview(
                                s_req_json, sizeof(s_req_json),
                                sx_tot, sy_tot, ang_tot, 0.0, 0.0,
                                dx_tot, dy_tot, s_state.tx_flip_h, s_state.tx_flip_v);
                            if (n > 0) {
                                (void)submit_exec_json(s_req_json, (uint32_t)n, NULL);
                                mark_overlay_dirty(0);
                                last_send = (ULONGINT)TickCount();
                            }
                        }
                    }
                    sp_docwin_xor_rect_mac(dw, prev_ox0, prev_oy0, prev_ox1, prev_oy1);
                    prev = cur;
                }
            }
            sp_docwin_xor_rect_mac(dw, prev_ox0, prev_oy0, prev_ox1, prev_oy1);
            if (changed) {
                s_overlay_tx_preview_pending = 1;
                mark_overlay_dirty(0);
            }
        }
        return;
    }

    if (s_state.active_tool == SP_TOOL_ZOOM) {
        int new_z = s_state.zoom_pct;
        uint32_t i;
        if (modifiers & optionKey) {
            for (i = SP_ZOOM_PRESET_COUNT; i > 0u; --i) {
                int z = sp_zoom_preset_pct(i - 1u);
                if (z < s_state.zoom_pct) { new_z = z; break; }
            }
        } else {
            for (i = 0u; i < SP_ZOOM_PRESET_COUNT; ++i) {
                int z = sp_zoom_preset_pct(i);
                if (z > s_state.zoom_pct) { new_z = z; break; }
            }
        }
        if (new_z != s_state.zoom_pct && sp_state_set_zoom(&s_state, new_z)) {
            sp_docwin_zoom_centered(dw, s_state.doc_w, s_state.doc_h, new_z, local.h, local.v);
            sp_docwin_sync_scrollbars_mac(dw, &s_state);
            send_view_scale(dw);
            queue_all_visible(dw);
            sp_shell_refresh_all_mac();
        }
        return;
    }
    if (s_state.active_tool == SP_TOOL_MOVE) {
        Point prev = local, cur = local;
        int ex, ey, mdx, mdy, ox0, oy0, ox1, oy1;
        sp_docwin_doc_to_view(dw, 0, 0, &ox0, &oy0);
        sp_docwin_doc_to_view(dw, (int)s_state.doc_w, (int)s_state.doc_h, &ox1, &oy1);
        sp_docwin_xor_rect_mac(dw, ox0, oy0, ox1, oy1);
        while (StillDown()) {
            GetMouse(&cur);
            cur.h = (short)(cur.h - dw->ruler_offset);
            cur.v = (short)(cur.v - dw->ruler_offset);
            if (cur.h != prev.h || cur.v != prev.v) {
                sp_docwin_xor_rect_mac(dw, ox0 + (prev.h - local.h), oy0 + (prev.v - local.v),
                                       ox1 + (prev.h - local.h), oy1 + (prev.v - local.v));
                sp_docwin_xor_rect_mac(dw, ox0 + (cur.h - local.h), oy0 + (cur.v - local.v),
                                       ox1 + (cur.h - local.h), oy1 + (cur.v - local.v));
                prev = cur;
            }
        }
        sp_docwin_xor_rect_mac(dw, ox0 + (prev.h - local.h), oy0 + (prev.v - local.v),
                               ox1 + (prev.h - local.h), oy1 + (prev.v - local.v));
        sp_docwin_view_to_doc(dw, prev.h, prev.v, &ex, &ey);
        snap_doc_point(dw, ex, ey, &ex, &ey);
        mdx = ex - dx;
        mdy = ey - dy;
        if (mdx != 0 || mdy != 0) {
            uint64_t lid = (s_state.selected_layer < s_state.layer_count)
                ? s_state.layers[s_state.selected_layer].id : 0u;
            int n = sp_wire_fmt_layer_translate(s_req_json, sizeof(s_req_json), mdx, mdy, lid);
            s_state.move_last_dx = mdx;
            s_state.move_last_dy = mdy;
            if (n > 0) submit_exec_json(s_req_json, (uint32_t)n, "Moving layer...");
            sp_shell_refresh_all_mac();
        }
        return;
    }
    if (s_state.active_tool == SP_TOOL_GRADIENT) {
        Point prev = local, cur = local;
        int ex, ey, n;
        uint64_t lid = 0u;
        if (dw->is_engine_doc && s_state.selected_layer < s_state.layer_count &&
            sp_layer_is_non_raster(&s_state.layers[s_state.selected_layer])) {
            sp_state_set_status_notice(&s_state, "Select a raster layer to paint gradient.", 180u);
            if (dw) sp_docwin_inval_status_mac(dw);
            return;
        }
        sp_docwin_xor_line_mac(dw, local.h, local.v, prev.h, prev.v);
        while (StillDown()) {
            GetMouse(&cur);
            cur.h = (short)(cur.h - dw->ruler_offset);
            cur.v = (short)(cur.v - dw->ruler_offset);
            if (cur.h != prev.h || cur.v != prev.v) {
                sp_docwin_xor_line_mac(dw, local.h, local.v, prev.h, prev.v);
                sp_docwin_xor_line_mac(dw, local.h, local.v, cur.h, cur.v);
                prev = cur;
            }
        }
        sp_docwin_xor_line_mac(dw, local.h, local.v, prev.h, prev.v);
        sp_docwin_view_to_doc(dw, prev.h, prev.v, &ex, &ey);
        if (s_state.selected_layer < s_state.layer_count) {
            lid = s_state.layers[s_state.selected_layer].id;
        }
        n = sp_wire_fmt_gradient_for_layer(s_req_json, sizeof(s_req_json), lid,
                                           dx, dy, ex, ey,
                                           s_state.fg_rgba, s_state.bg_rgba,
                                           s_state.gradient_shape,
                                           s_state.gradient_reverse,
                                           s_state.gradient_opacity);
        if (n > 0) submit_exec_json(s_req_json, (uint32_t)n, "Applying gradient...");
        return;
    }
    if (s_state.active_tool == SP_TOOL_EYEDROPPER) {
        int n;
        if (dx < 0 || dy < 0 ||
            (uint32_t)dx >= s_state.doc_w || (uint32_t)dy >= s_state.doc_h) {
            sp_state_set_status(&s_state, "Click inside image to sample color.");
            sp_docwin_inval_status_mac(dw);
            return;
        }
        n = sp_wire_fmt_color_sample(s_req_json, sizeof(s_req_json), dx, dy);
        s_sample_target_bg = ((modifiers & optionKey) != 0) ? 1 : 0;
        if (n > 0 && submit_exec_json(s_req_json, (uint32_t)n, "Sampling color...")) {
            s_pending_color_sample = 1;
        }
        return;
    }
    if (s_state.active_tool == SP_TOOL_BUCKET) {
        int n;
        uint64_t lid = 0u;
        if (dx < 0 || dy < 0 ||
            (uint32_t)dx >= s_state.doc_w || (uint32_t)dy >= s_state.doc_h) {
            sp_state_set_status(&s_state, "Click inside image to fill.");
            sp_docwin_inval_status_mac(dw);
            return;
        }
        if (dw->is_engine_doc && s_state.selected_layer < s_state.layer_count &&
            sp_layer_is_non_raster(&s_state.layers[s_state.selected_layer])) {
            sp_state_set_status_notice(&s_state, "Select a raster layer to fill.", 180u);
            sp_docwin_inval_status_mac(dw);
            return;
        }
        if (s_state.selected_layer < s_state.layer_count) {
            lid = s_state.layers[s_state.selected_layer].id;
        }
        n = sp_wire_fmt_paint_fill_for_layer(s_req_json, sizeof(s_req_json),
                                             dx, dy, s_state.fg_rgba,
                                             s_state.wand_tolerance,
                                             s_state.wand_contiguous,
                                             s_state.brush_opacity,
                                             lid);
        if (n > 0) submit_exec_json(s_req_json, (uint32_t)n, "Filling...");
        return;
    }
    if (s_state.active_tool == SP_TOOL_MAGIC_WAND) {
        char xbuf[24], ybuf[24], tbuf[24], pbuf[128];
        int cx = dx, cy = dy;
        if (cx < 0) cx = 0;
        if (cy < 0) cy = 0;
        if (s_state.doc_w > 0 && cx >= (int)s_state.doc_w) cx = (int)s_state.doc_w - 1;
        if (s_state.doc_h > 0 && cy >= (int)s_state.doc_h) cy = (int)s_state.doc_h - 1;
        sp_fmt_u64(xbuf, (uint64_t)cx);
        sp_fmt_u64(ybuf, (uint64_t)cy);
        sp_fmt_u64(tbuf, (uint64_t)s_state.wand_tolerance);
        snprintf(pbuf, sizeof(pbuf), "{\"x\":%s,\"y\":%s,\"tolerance\":%s,\"contiguous\":%s}",
                 xbuf, ybuf, tbuf, s_state.wand_contiguous ? "true" : "false");
        if (submit_simple_exec("select.magicWand", pbuf, "Selecting...")) {
            s_pending_sel_refresh = 1;
        }
        return;
    }
    if (s_state.active_tool == SP_TOOL_TYPE) {
        int is_edit = ((modifiers & optionKey) != 0 &&
                       s_state.selected_layer < s_state.layer_count &&
                       s_state.layers[s_state.selected_layer].is_text) ? 1 : 0;
        int cx, cy;
        sp_clamp_doc_point(dx, dy, s_state.doc_w, s_state.doc_h, &cx, &cy);
        open_text_dialog(is_edit, (float)cx, (float)cy);
        return;
    }
    if (s_state.active_tool == SP_TOOL_CROP) {
        SpCropHandle hit = sp_crop_hit_handle(&dw->crop, dw, local.h, local.v);
        if (hit != SP_CROP_NONE) {
            int pdx = dx, pdy = dy;
            while (StillDown()) {
                Point cur;
                int ndx, ndy;
                GetMouse(&cur);
                cur.h = (short)(cur.h - dw->ruler_offset);
                cur.v = (short)(cur.v - dw->ruler_offset);
                sp_docwin_view_to_doc(dw, cur.h, cur.v, &ndx, &ndy);
                if (ndx != pdx || ndy != pdy) {
                    sp_crop_drag(&dw->crop, hit, ndx - pdx, ndy - pdy, s_state.doc_w, s_state.doc_h);
                    pdx = ndx;
                    pdy = ndy;
                    sp_docwin_inval_canvas_mac(dw);
                    sp_shell_handle_update_mac(dw->window);
                }
            }
        } else {
            Point prev = local, cur = local;
            int ex, ey, rx, ry, rw, rh;
            sp_docwin_xor_rect_mac(dw, local.h, local.v, prev.h, prev.v);
            while (StillDown()) {
                GetMouse(&cur);
                cur.h = (short)(cur.h - dw->ruler_offset);
                cur.v = (short)(cur.v - dw->ruler_offset);
                if (cur.h != prev.h || cur.v != prev.v) {
                    sp_docwin_xor_rect_mac(dw, local.h, local.v, prev.h, prev.v);
                    sp_docwin_xor_rect_mac(dw, local.h, local.v, cur.h, cur.v);
                    prev = cur;
                }
            }
            sp_docwin_xor_rect_mac(dw, local.h, local.v, prev.h, prev.v);
            sp_docwin_view_to_doc(dw, prev.h, prev.v, &ex, &ey);
            snap_doc_point(dw, ex, ey, &ex, &ey);
            if (sp_normalize_doc_rect(dx, dy, ex, ey, s_state.doc_w, s_state.doc_h, &rx, &ry, &rw, &rh)) {
                dw->crop.active = 1;
                dw->crop.x0 = rx;
                dw->crop.y0 = ry;
                dw->crop.x1 = rx + rw;
                dw->crop.y1 = ry + rh;
                sp_state_set_status(&s_state, "Crop ready: Return to apply, Esc to cancel.");
                sp_docwin_inval_canvas_mac(dw);
            }
        }
        return;
    }
    if (s_state.active_tool == SP_TOOL_BRUSH || s_state.active_tool == SP_TOOL_ERASER) {
        Point prev = local;
        uint8_t rgba[4];

        if (!dw->is_engine_doc) {
            sp_state_set_status_notice(
                &s_state,
                (s_hybrid_online && s_hybrid.open_ok && s_engine_phase != SP_EP_READY)
                    ? "Creating document; wait..."
                    : "Engine offline; connect to edit.",
                180u);
            sp_docwin_inval_status_mac(dw);
            return;
        }
        if (!sp_state_can_submit_stroke(&s_state, dw->is_engine_doc,
                                        s_engine_phase == SP_EP_READY)) {
            if (dw->is_engine_doc && s_engine_phase != SP_EP_READY) {
                sp_state_set_status(&s_state, "Engine busy; wait before painting.");
            } else if (dw->is_engine_doc && s_state.selected_layer < s_state.layer_count &&
                       sp_layer_is_non_raster(&s_state.layers[s_state.selected_layer])) {
                sp_state_set_status_notice(&s_state, "Select a raster layer to paint.", 180u);
                if (dw) sp_docwin_inval_status_mac(dw);
                return;
            }
            sp_shell_refresh_all_mac();
            return;
        }

        if (s_state.active_tool == SP_TOOL_ERASER) {
            rgba[0] = 242; rgba[1] = 242; rgba[2] = 242; rgba[3] = 255;
        } else {
            memcpy(rgba, s_state.fg_rgba, 4);
        }

        if (dw->is_engine_doc && use_shm_surface() && s_hybrid_online &&
            s_hybrid.open_ok && s_engine_phase == SP_EP_READY) {
            /* Non-blocking 3-state pipelined live brush streaming over HostShmSurface.
             * GetMouse() is sampled on every StillDown() iteration without waiting on IPC,
             * and broker/SHM polling is tick-paced (<= 60 Hz) to avoid lock contention. */
            enum { SP_PIPE_IDLE = 0, SP_PIPE_WAIT_EXEC = 1, SP_PIPE_WAIT_RENDER = 2 };
            static uint32_t s_live_stroke_seq = 0u;
            const SheepHybridTransport *tr = SheepHybridMacTransport();
            SheepHybridEventHandlers handlers;
            SpLiveStrokePumpCtx ctx;
            SpLivePaintQueue q;
            char ckey[24];
            uint64_t layer_id = s_state.layers[s_state.selected_layer].id;
            int is_eraser = (s_state.active_tool == SP_TOOL_ERASER) ? 1 : 0;
            int allow_preview = sp_live_paint_allow_qd_preview(
                is_eraser, s_state.brush_opacity, s_state.brush_flow);
            float chunk_pts[48][3];
            size_t chunk_n = 0u;
            int pipe_state = SP_PIPE_IDLE;
            int live_ok = 1;
            int did_submit = 0;
            int preview_dirty_valid = 0;
            int inflight_dirty_valid = 0;
            int render_dirty_valid = 0;
            int final_dirty_valid = 0;
            Rect preview_dirty_r, inflight_dirty_r, render_dirty_r, final_dirty_r;
            uint32_t pre_seq = 0u;
            uint32_t now_t = (uint32_t)TickCount();
            uint32_t exec_start_tick = now_t;
            uint32_t render_start_tick = now_t;
            uint32_t last_submit_tick = now_t;
            uint32_t last_poll_tick = now_t;
            uint32_t handled = 0u;
            int rx0, ry0, rx1, ry1;

            memset(&preview_dirty_r, 0, sizeof(preview_dirty_r));
            memset(&inflight_dirty_r, 0, sizeof(inflight_dirty_r));
            memset(&render_dirty_r, 0, sizeof(render_dirty_r));
            memset(&final_dirty_r, 0, sizeof(final_dirty_r));
            memset(&ctx, 0, sizeof(ctx));
            memset(&handlers, 0, sizeof(handlers));
            handlers.on_job_reply = live_stroke_on_job_reply;
            handlers.on_job_error = live_stroke_on_job_error;
            handlers.on_session_closed = live_stroke_on_session_closed;
            handlers.user_ctx = &ctx;

            /* Cancel any deferred idle inspect so rapid back-to-back strokes stay instant. */
            s_deferred_inspect_tick = 0u;

            snprintf(ckey, sizeof(ckey), "bs%u", (unsigned)(++s_live_stroke_seq));
            sp_live_q_init(&q, (float)dx, (float)dy);

            chunk_pts[0][0] = (float)dx;
            chunk_pts[0][1] = (float)dy;
            chunk_pts[0][2] = 1.0f;
            chunk_n = 1u;
            if (sp_stroke_dirty_view_rect(chunk_pts, chunk_n, (int)s_state.brush_size,
                                          (dw->scroll_x > 0) ? dw->scroll_x : 0,
                                          (dw->scroll_y > 0) ? dw->scroll_y : 0,
                                          dw->zoom_pct > 0 ? dw->zoom_pct : 100,
                                          dw->canvas_w, dw->canvas_h,
                                          &rx0, &ry0, &rx1, &ry1)) {
                union_view_rect(&inflight_dirty_valid, &inflight_dirty_r, rx0, ry0, rx1, ry1);
                union_view_rect(&final_dirty_valid, &final_dirty_r, rx0, ry0, rx1, ry1);
            }
            if (submit_live_paint_chunk(dw, ckey, layer_id, rgba, is_eraser,
                                        chunk_pts, chunk_n, &ctx)) {
                did_submit = 1;
                pipe_state = SP_PIPE_WAIT_EXEC;
                exec_start_tick = last_submit_tick = last_poll_tick = (uint32_t)TickCount();
                /* Draw local QD preview only after initial submit succeeds so a failed
                 * submit never leaves an orphaned dot on the canvas. */
                if (allow_preview) {
                    sp_docwin_draw_drag_dot_mac(dw, local.h, local.v, s_state.brush_size, rgba);
                    qd_preview_rect_for_seg(dw, local.h, local.v, local.h, local.v,
                                            s_state.brush_size, &preview_dirty_valid, &preview_dirty_r);
                    union_rect_ptr(&inflight_dirty_valid, &inflight_dirty_r, &preview_dirty_r);
                    union_rect_ptr(&final_dirty_valid, &final_dirty_r, &preview_dirty_r);
                    preview_dirty_valid = 0;
                }
            } else {
                live_ok = 0;
            }

            while (live_ok && StillDown()) {
                Point cur;
                GetMouse(&cur);
                cur.h = (short)(cur.h - dw->ruler_offset);
                cur.v = (short)(cur.v - dw->ruler_offset);
                if (cur.h != prev.h || cur.v != prev.v) {
                    int ndx, ndy;
                    if (allow_preview) {
                        sp_docwin_draw_drag_seg_mac(dw, prev.h, prev.v, cur.h, cur.v,
                                                    s_state.brush_size, rgba);
                        qd_preview_rect_for_seg(dw, prev.h, prev.v, cur.h, cur.v,
                                                s_state.brush_size,
                                                &preview_dirty_valid, &preview_dirty_r);
                        union_rect_ptr(&final_dirty_valid, &final_dirty_r, &preview_dirty_r);
                    }
                    sp_docwin_view_to_doc(dw, cur.h, cur.v, &ndx, &ndy);
                    sp_live_q_push(&q, (float)ndx, (float)ndy);
                    prev = cur;
                }

                now_t = (uint32_t)TickCount();
                if (pipe_state == SP_PIPE_WAIT_EXEC) {
                    if (now_t != last_poll_tick) {
                        last_poll_tick = now_t;
                        if (SheepHybridPump(&s_hybrid, tr, s_tile_buf, (uint32_t)sizeof(s_tile_buf),
                                            &handlers, &handled) != 0) {
                            if (!ctx.done) {
                                ctx.ok = 0;
                                ctx.err_code = s_hybrid.last_err_code;
                            } else if (ctx.ok && inflight_dirty_valid) {
                                note_pending_blit(dw->engine_handle, &inflight_dirty_r);
                            }
                            live_ok = handle_live_stroke_exec_done(dw, &ctx);
                            inflight_dirty_valid = 0;
                            pipe_state = SP_PIPE_IDLE;
                        } else if (ctx.done || ctx.session_closed) {
                            if (!handle_live_stroke_exec_done(dw, &ctx)) {
                                live_ok = 0;
                                pipe_state = SP_PIPE_IDLE;
                            } else if (allow_preview) {
                                /* Keep round QuickDraw dabs uninterrupted during StillDown() so
                                 * rectangular SHM CopyBits never wipes newer arcs mid-circle;
                                 * mouse-up swaps in the exact anti-aliased SHM render once. */
                                inflight_dirty_valid = 0;
                                pipe_state = SP_PIPE_IDLE;
                            } else if (ensure_doc_surface(dw) && dw->use_surface &&
                                       dw->surface_gen != 0u && dw->surface_canvas.gworld) {
                                const Rect *rptr = NULL;
                                render_dirty_valid = inflight_dirty_valid;
                                render_dirty_r = inflight_dirty_r;
                                rptr = render_dirty_valid ? &render_dirty_r : NULL;
                                pre_seq = dw->surface_canvas.last_seq;
                                dw->surface_dirty = 1;
                                if (!pump_doc_surface_rect(dw, rptr) || dw->surface_dirty) {
                                    inflight_dirty_valid = 0;
                                    render_dirty_valid = 0;
                                    pipe_state = SP_PIPE_IDLE;
                                } else if (dw->surface_canvas.last_seq != pre_seq) {
                                    inflight_dirty_valid = 0;
                                    render_dirty_valid = 0;
                                    pipe_state = SP_PIPE_IDLE;
                                } else {
                                    render_start_tick = now_t;
                                    pipe_state = SP_PIPE_WAIT_RENDER;
                                }
                            } else {
                                inflight_dirty_valid = 0;
                                pipe_state = SP_PIPE_IDLE;
                            }
                        } else if ((uint32_t)(now_t - exec_start_tick) >= 120u) {
                            (void)handle_live_stroke_exec_done(dw, &ctx);
                            live_ok = 0;
                            pipe_state = SP_PIPE_IDLE;
                        }
                    }
                } else if (pipe_state == SP_PIPE_WAIT_RENDER) {
                    if (now_t != last_poll_tick) {
                        const Rect *rptr = render_dirty_valid ? &render_dirty_r : NULL;
                        last_poll_tick = now_t;
                        if (!pump_doc_surface_rect(dw, rptr) || dw->surface_dirty) {
                            inflight_dirty_valid = 0;
                            render_dirty_valid = 0;
                            pipe_state = SP_PIPE_IDLE;
                        } else if (dw->surface_canvas.last_seq != pre_seq) {
                            inflight_dirty_valid = 0;
                            render_dirty_valid = 0;
                            pipe_state = SP_PIPE_IDLE;
                        } else if ((uint32_t)(now_t - render_start_tick) >= 6u && q.count > 1u) {
                            /* Worker render lagged >100ms under load; stash dirty rect and keep
                             * streaming points so input never stalls. */
                            note_pending_blit(dw->engine_handle, rptr);
                            inflight_dirty_valid = 0;
                            render_dirty_valid = 0;
                            pipe_state = SP_PIPE_IDLE;
                        }
                    }
                } else if (q.count > 1u &&
                           (q.count >= 24u || (uint32_t)(now_t - last_submit_tick) >= 2u)) {
                    if (sp_live_q_take_chunk(&q, chunk_pts, 48u, &chunk_n) > 1u) {
                        if (sp_stroke_dirty_view_rect(chunk_pts, chunk_n, (int)s_state.brush_size,
                                                      (dw->scroll_x > 0) ? dw->scroll_x : 0,
                                                      (dw->scroll_y > 0) ? dw->scroll_y : 0,
                                                      dw->zoom_pct > 0 ? dw->zoom_pct : 100,
                                                      dw->canvas_w, dw->canvas_h,
                                                      &rx0, &ry0, &rx1, &ry1)) {
                            union_view_rect(&inflight_dirty_valid, &inflight_dirty_r,
                                            rx0, ry0, rx1, ry1);
                            union_view_rect(&final_dirty_valid, &final_dirty_r,
                                            rx0, ry0, rx1, ry1);
                        }
                        if (preview_dirty_valid) {
                            union_rect_ptr(&inflight_dirty_valid, &inflight_dirty_r,
                                           &preview_dirty_r);
                            union_rect_ptr(&final_dirty_valid, &final_dirty_r,
                                           &preview_dirty_r);
                            preview_dirty_valid = 0;
                        }
                        if (submit_live_paint_chunk(dw, ckey, layer_id, rgba, is_eraser,
                                                    chunk_pts, chunk_n, &ctx)) {
                            did_submit = 1;
                            pipe_state = SP_PIPE_WAIT_EXEC;
                            exec_start_tick = last_submit_tick = last_poll_tick = now_t;
                        } else {
                            live_ok = 0;
                        }
                    }
                }
            }

            /* Capture final pointer location on mouse-up. */
            if (live_ok) {
                Point cur;
                GetMouse(&cur);
                cur.h = (short)(cur.h - dw->ruler_offset);
                cur.v = (short)(cur.v - dw->ruler_offset);
                if (cur.h != prev.h || cur.v != prev.v) {
                    int ndx, ndy;
                    if (allow_preview) {
                        sp_docwin_draw_drag_seg_mac(dw, prev.h, prev.v, cur.h, cur.v,
                                                    s_state.brush_size, rgba);
                        qd_preview_rect_for_seg(dw, prev.h, prev.v, cur.h, cur.v,
                                                s_state.brush_size,
                                                &preview_dirty_valid, &preview_dirty_r);
                        union_rect_ptr(&final_dirty_valid, &final_dirty_r, &preview_dirty_r);
                    }
                    sp_docwin_view_to_doc(dw, cur.h, cur.v, &ndx, &ndy);
                    sp_live_q_push(&q, (float)ndx, (float)ndy);
                    prev = cur;
                }
            }

            /* Finish any in-flight OP_EXEC tick-paced. */
            if (pipe_state == SP_PIPE_WAIT_EXEC) {
                while (!ctx.done && !ctx.session_closed &&
                       (uint32_t)((uint32_t)TickCount() - exec_start_tick) < 120u) {
                    now_t = (uint32_t)TickCount();
                    if (now_t == last_poll_tick) continue;
                    last_poll_tick = now_t;
                    if (SheepHybridPump(&s_hybrid, tr, s_tile_buf, (uint32_t)sizeof(s_tile_buf),
                                        &handlers, &handled) != 0) {
                        if (!ctx.done) {
                            ctx.ok = 0;
                            ctx.err_code = s_hybrid.last_err_code;
                        }
                        break;
                    }
                }
                if (!handle_live_stroke_exec_done(dw, &ctx)) {
                    live_ok = 0;
                }
                pipe_state = SP_PIPE_IDLE;
            }

            /* Flush any remaining queued points in chunks (handles >48 pts after lag). */
            while (live_ok && q.count > 1u &&
                   sp_live_q_take_chunk(&q, chunk_pts, 48u, &chunk_n) > 1u) {
                if (sp_stroke_dirty_view_rect(chunk_pts, chunk_n, (int)s_state.brush_size,
                                              (dw->scroll_x > 0) ? dw->scroll_x : 0,
                                              (dw->scroll_y > 0) ? dw->scroll_y : 0,
                                              dw->zoom_pct > 0 ? dw->zoom_pct : 100,
                                              dw->canvas_w, dw->canvas_h,
                                              &rx0, &ry0, &rx1, &ry1)) {
                    union_view_rect(&final_dirty_valid, &final_dirty_r, rx0, ry0, rx1, ry1);
                }
                if (preview_dirty_valid) {
                    union_rect_ptr(&final_dirty_valid, &final_dirty_r, &preview_dirty_r);
                    preview_dirty_valid = 0;
                }
                if (!submit_live_paint_chunk(dw, ckey, layer_id, rgba, is_eraser,
                                             chunk_pts, chunk_n, &ctx)) {
                    live_ok = 0;
                    break;
                }
                did_submit = 1;
                exec_start_tick = (uint32_t)TickCount();
                last_poll_tick = exec_start_tick - 1u;
                while (!ctx.done && !ctx.session_closed &&
                       (uint32_t)((uint32_t)TickCount() - exec_start_tick) < 120u) {
                    now_t = (uint32_t)TickCount();
                    if (now_t == last_poll_tick) continue;
                    last_poll_tick = now_t;
                    if (SheepHybridPump(&s_hybrid, tr, s_tile_buf, (uint32_t)sizeof(s_tile_buf),
                                        &handlers, &handled) != 0) {
                        if (!ctx.done) {
                            ctx.ok = 0;
                            ctx.err_code = s_hybrid.last_err_code;
                        }
                        break;
                    }
                }
                if (!handle_live_stroke_exec_done(dw, &ctx)) {
                    live_ok = 0;
                    break;
                }
            }

            /* Final SHM render covering the union of all dirty + preview rects so 100%
             * of any local QuickDraw preview is replaced by anti-aliased PhotoCraft pixels
             * even if a later chunk errored. If offline/render fails, invalidate the window
             * rect so the cached GWorld wipes any orphaned QuickDraw preview. */
            if (preview_dirty_valid) {
                union_rect_ptr(&final_dirty_valid, &final_dirty_r, &preview_dirty_r);
                preview_dirty_valid = 0;
            }
            {
                int repainted = 0;
                if (did_submit && s_hybrid_online && s_engine_phase == SP_EP_READY &&
                    ensure_doc_surface(dw) && dw->use_surface &&
                    dw->surface_gen != 0u && dw->surface_canvas.gworld) {
                    const Rect *fptr = final_dirty_valid ? &final_dirty_r : NULL;
                    uint32_t wait_start;
                    pre_seq = dw->surface_canvas.last_seq;
                    dw->surface_dirty = 1;
                    if (pump_doc_surface_rect(dw, fptr) && !dw->surface_dirty) {
                        if (dw->surface_canvas.last_seq != pre_seq) {
                            repainted = 1;
                        } else {
                            wait_start = (uint32_t)TickCount();
                            last_poll_tick = wait_start;
                            while (dw->surface_canvas.last_seq == pre_seq &&
                                   s_hybrid_online && !dw->surface_dirty &&
                                   (uint32_t)((uint32_t)TickCount() - wait_start) < 12u) {
                                now_t = (uint32_t)TickCount();
                                if (now_t == last_poll_tick) continue;
                                last_poll_tick = now_t;
                                if (!pump_doc_surface_rect(dw, fptr)) break;
                            }
                            if (dw->surface_canvas.last_seq != pre_seq) repainted = 1;
                        }
                    }
                }
                if (!repainted && allow_preview && final_dirty_valid && dw->window) {
                    Rect inval_r;
                    GrafPtr saved_p;
                    int ro = dw->ruler_offset;
                    SetRect(&inval_r,
                            (short)(ro + final_dirty_r.left),
                            (short)(ro + final_dirty_r.top),
                            (short)(ro + final_dirty_r.right),
                            (short)(ro + final_dirty_r.bottom));
                    GetPort(&saved_p);
                    SetPort(dw->window);
                    InvalRect(&inval_r);
                    SetPort(saved_p);
                }
            }

            if (did_submit && s_hybrid_online) {
                (void)sp_state_commit_stroke(&s_state);
                s_state.dirty = 1;
                sp_docwin_inval_status_mac(dw);
                /* Defer full SP_OP_INSPECT until ~750 ms idle pause so rapid strokes never contend. */
                {
                    uint32_t due = (uint32_t)TickCount() + 45u;
                    s_deferred_inspect_tick = (due == 0u) ? 1u : due;
                    s_deferred_inspect_slot = sp_shell_active_doc_idx_mac();
                    s_deferred_inspect_handle = dw->engine_handle;
                }
            }
            return;
        }

        /* Fallback (non-SHM tile path): lightweight QuickDraw preview during StillDown(). */
        sp_docwin_draw_drag_dot_mac(dw, local.h, local.v, s_state.brush_size, rgba);
        sp_stroke_collector_init(&s_stroke_col, dx, dy);

        while (StillDown()) {
            Point cur;
            GetMouse(&cur);
            cur.h = (short)(cur.h - dw->ruler_offset);
            cur.v = (short)(cur.v - dw->ruler_offset);
            if (cur.h != prev.h || cur.v != prev.v) {
                int ndx, ndy;
                sp_docwin_draw_drag_seg_mac(dw, prev.h, prev.v, cur.h, cur.v, s_state.brush_size, rgba);
                sp_docwin_view_to_doc(dw, cur.h, cur.v, &ndx, &ndy);
                sp_stroke_collector_push(&s_stroke_col, ndx, ndy);
                prev = cur;
            }
        }
        sp_stroke_collector_finish(&s_stroke_col);

        {
            int len = sp_wire_fmt_apply_stroke(s_req_json, sizeof(s_req_json),
                                               s_state.layers[s_state.selected_layer].id,
                                               rgba, s_state.brush_size,
                                               s_stroke_col.pts, s_stroke_col.count);
            if (len <= 0) {
                sp_state_set_status_notice(&s_state, "Stroke too large to encode.", 180u);
                sp_docwin_inval_status_mac(dw);
                sp_shell_refresh_all_mac();
                return;
            }
            if (sp_state_commit_stroke(&s_state) && dw->is_engine_doc) {
                s_state.ink.rev = s_state.doc_rev;
                s_pending_inspect_refresh = 1;
                s_pending_inspect_slot = sp_shell_active_doc_idx_mac();
                s_pending_inspect_handle = dw->engine_handle;
                submit_op(SP_OP_APPLY_STROKE, s_req_json, (uint32_t)len, "Applying stroke...", 1);
            }
        }
        sp_shell_refresh_all_mac();
        return;
    }
    if (s_state.active_tool == SP_TOOL_MARQUEE_RECT ||
        s_state.active_tool == SP_TOOL_MARQUEE_ELLIPSE) {
        Point prev = local, cur = local;
        int ex, ey, rx, ry, rw, rh;
        int is_ell = (s_state.active_tool == SP_TOOL_MARQUEE_ELLIPSE);
        char b0[24], b1[24], b2[24], b3[24], pbuf[128];
        if (!dw->is_engine_doc) {
            sp_state_set_status_notice(
                &s_state,
                (s_hybrid_online && s_hybrid.open_ok && s_engine_phase != SP_EP_READY)
                    ? "Creating document; wait..."
                    : "Engine offline; connect to edit.",
                180u);
            sp_docwin_inval_status_mac(dw);
            return;
        }
        if (is_ell) sp_docwin_xor_oval_mac(dw, local.h, local.v, prev.h, prev.v);
        else sp_docwin_xor_rect_mac(dw, local.h, local.v, prev.h, prev.v);
        while (StillDown()) {
            GetMouse(&cur);
            cur.h = (short)(cur.h - dw->ruler_offset);
            cur.v = (short)(cur.v - dw->ruler_offset);
            if (cur.h != prev.h || cur.v != prev.v) {
                if (is_ell) {
                    sp_docwin_xor_oval_mac(dw, local.h, local.v, prev.h, prev.v);
                    sp_docwin_xor_oval_mac(dw, local.h, local.v, cur.h, cur.v);
                } else {
                    sp_docwin_xor_rect_mac(dw, local.h, local.v, prev.h, prev.v);
                    sp_docwin_xor_rect_mac(dw, local.h, local.v, cur.h, cur.v);
                }
                prev = cur;
            }
        }
        if (is_ell) sp_docwin_xor_oval_mac(dw, local.h, local.v, prev.h, prev.v);
        else sp_docwin_xor_rect_mac(dw, local.h, local.v, prev.h, prev.v);

        sp_docwin_view_to_doc(dw, prev.h, prev.v, &ex, &ey);
        snap_doc_point(dw, dx, dy, &dx, &dy);
        snap_doc_point(dw, ex, ey, &ex, &ey);
        if (!sp_normalize_doc_rect(dx, dy, ex, ey, s_state.doc_w, s_state.doc_h, &rx, &ry, &rw, &rh)) return;
        sp_fmt_u64(b0, (uint64_t)rx);
        sp_fmt_u64(b1, (uint64_t)ry);
        sp_fmt_u64(b2, (uint64_t)rw);
        sp_fmt_u64(b3, (uint64_t)rh);
        snprintf(pbuf, sizeof(pbuf), "{\"x\":%s,\"y\":%s,\"w\":%s,\"h\":%s}", b0, b1, b2, b3);
        if (submit_simple_exec(is_ell ? "select.ellipse" : "select.rect", pbuf, "Selecting...")) {
            s_pending_sel_refresh = 1;
        }
        return;
    }
    if (s_state.active_tool == SP_TOOL_LASSO) {
        static int raw_doc[256][2];
        static int view_pts[256][2];
        int simp[SP_MAX_LASSO_POINTS][2];
        size_t cnt = 0u, simp_cnt;
        Point prev = local;
        int cx, cy;
        sp_clamp_doc_point(dx, dy, s_state.doc_w, s_state.doc_h, &cx, &cy);
        raw_doc[0][0] = cx; raw_doc[0][1] = cy;
        view_pts[0][0] = local.h; view_pts[0][1] = local.v;
        cnt = 1u;
        while (StillDown() && cnt < 256u) {
            Point cur;
            GetMouse(&cur);
            cur.h = (short)(cur.h - dw->ruler_offset);
            cur.v = (short)(cur.v - dw->ruler_offset);
            if (cur.h != prev.h || cur.v != prev.v) {
                int ndx, ndy;
                if (cnt >= 2u) sp_docwin_xor_poly_mac(dw, view_pts, cnt);
                sp_docwin_view_to_doc(dw, cur.h, cur.v, &ndx, &ndy);
                sp_clamp_doc_point(ndx, ndy, s_state.doc_w, s_state.doc_h, &cx, &cy);
                raw_doc[cnt][0] = cx; raw_doc[cnt][1] = cy;
                view_pts[cnt][0] = cur.h; view_pts[cnt][1] = cur.v;
                cnt++;
                sp_docwin_xor_poly_mac(dw, view_pts, cnt);
                prev = cur;
            }
        }
        if (cnt >= 2u) sp_docwin_xor_poly_mac(dw, view_pts, cnt);
        simp_cnt = sp_lasso_simplify(raw_doc, cnt, s_state.doc_w, s_state.doc_h,
                                     simp, SP_MAX_LASSO_POINTS);
        if (simp_cnt >= 3u) {
            int n = sp_wire_fmt_select_lasso(s_req_json, sizeof(s_req_json), simp, simp_cnt, 1);
            if (n > 0 && submit_exec_json(s_req_json, (uint32_t)n, "Lasso...")) {
                s_pending_sel_refresh = 1;
            }
        }
        return;
    }
    if (s_state.active_tool == SP_TOOL_POLYGON_LASSO) {
        ULONGINT now_t = (ULONGINT)TickCount();
        int cx, cy;
        double zoom = (dw->zoom_pct > 0) ? (double)dw->zoom_pct : 100.0;
        double close_tol = 800.0 / zoom;
        int is_dbl;
        if (close_tol < 4.0) close_tol = 4.0;
        sp_clamp_doc_point(dx, dy, s_state.doc_w, s_state.doc_h, &cx, &cy);
        is_dbl = (s_poly_last_click_ticks != 0u &&
                  (uint32_t)(now_t - s_poly_last_click_ticks) <= 30u &&
                  (local.h - s_poly_last_vx) * (local.h - s_poly_last_vx) +
                  (local.v - s_poly_last_vy) * (local.v - s_poly_last_vy) <= 36);
        s_poly_last_click_ticks = now_t;
        s_poly_last_vx = local.h;
        s_poly_last_vy = local.v;
        if (sp_state_poly_count(&s_state) >= 3u &&
            (is_dbl || shui_poly_hit_close(&s_gesture, (double)cx, (double)cy, close_tol))) {
            submit_polygon_lasso(dw);
            return;
        }
        if (sp_state_poly_add(&s_state, cx, cy)) {
            (void)shui_poly_add(&s_gesture, (double)cx, (double)cy);
            if (dw->is_engine_doc && dw->engine_handle != 0u) {
                sp_docwin_set_overlay_mac(dw->engine_handle, &s_overlay, &s_gesture);
            }
            sp_state_set_status(&s_state, "Polygon Lasso: click vertices, dbl-click/Return closes.");
            sp_docwin_inval_canvas_mac(dw);
            sp_tools_ui_refresh_mac(&s_state);
        } else {
            submit_polygon_lasso(dw);
        }
        return;
    }
    if (s_state.active_tool == SP_TOOL_QUICK_SELECT) {
        float qpts[32][2];
        size_t qcnt = 0u;
        Point prev = local;
        int cx, cy, n;
        sp_clamp_doc_point(dx, dy, s_state.doc_w, s_state.doc_h, &cx, &cy);
        sp_docwin_draw_drag_dot_mac(dw, local.h, local.v, s_state.brush_size, s_state.fg_rgba);
        qpts[qcnt][0] = (float)cx; qpts[qcnt][1] = (float)cy; qcnt++;
        while (StillDown() && qcnt < 32u) {
            Point cur;
            GetMouse(&cur);
            cur.h = (short)(cur.h - dw->ruler_offset);
            cur.v = (short)(cur.v - dw->ruler_offset);
            if (cur.h != prev.h || cur.v != prev.v) {
                int ndx, ndy;
                sp_docwin_draw_drag_seg_mac(dw, prev.h, prev.v, cur.h, cur.v, s_state.brush_size, s_state.fg_rgba);
                sp_docwin_view_to_doc(dw, cur.h, cur.v, &ndx, &ndy);
                sp_clamp_doc_point(ndx, ndy, s_state.doc_w, s_state.doc_h, &cx, &cy);
                qpts[qcnt][0] = (float)cx; qpts[qcnt][1] = (float)cy; qcnt++;
                prev = cur;
            }
        }
        n = sp_wire_fmt_select_quick(s_req_json, sizeof(s_req_json),
                                     s_state.brush_size, "replace", qpts, qcnt);
        if (n > 0 && submit_exec_json(s_req_json, (uint32_t)n, "Quick Select...")) {
            s_pending_sel_refresh = 1;
        }
        sp_docwin_inval_canvas_mac(dw);
        return;
    }
    if (s_state.active_tool == SP_TOOL_PEN) {
        int cx, cy, hit0;
        double zoom = (dw->zoom_pct > 0) ? (double)dw->zoom_pct : 100.0;
        float tol = (float)(800.0 / zoom);
        if (tol < 4.0f) tol = 4.0f;
        sp_clamp_doc_point(dx, dy, s_state.doc_w, s_state.doc_h, &cx, &cy);
        sync_bezier_from_path(dw);
        hit0 = (s_path.knot_count >= 2 && !s_path.closed &&
                shui_bezier_hit_knot(&s_bezier, (float)cx, (float)cy, tol) == 0);
        if (hit0) {
            (void)sp_m10_path_close(&s_path, 1);
            s_active_path_knot = 0;
            sync_bezier_from_path(dw);
            sp_docwin_inval_canvas_mac(dw);
            sp_layers_ui_refresh_mac();
            sp_state_set_status_notice(&s_state, "Path closed; Return commits.", 120u);
            sp_docwin_inval_status_mac(dw);
            return;
        }
        {
            int idx = sp_m10_path_add_knot(&s_path, (double)cx, (double)cy);
            if (idx >= 0) {
                Point prev = local, cur = local;
                int dragged = 0;
                s_active_path_knot = idx;
                while (StillDown()) {
                    GetMouse(&cur);
                    cur.h = (short)(cur.h - dw->ruler_offset);
                    cur.v = (short)(cur.v - dw->ruler_offset);
                    if (cur.h != prev.h || cur.v != prev.v) {
                        int ex, ey;
                        double ddx, ddy;
                        dragged = 1;
                        sp_docwin_view_to_doc(dw, cur.h, cur.v, &ex, &ey);
                        ddx = (double)ex - (double)cx;
                        ddy = (double)ey - (double)cy;
                        (void)sp_m10_path_set_handles(&s_path, idx,
                                                      (double)cx - ddx, (double)cy - ddy,
                                                      (double)cx + ddx, (double)cy + ddy, 1);
                        sync_bezier_from_path(dw);
                        sp_docwin_inval_canvas_mac(dw);
                        sp_shell_handle_update_mac(dw->window);
                        prev = cur;
                    }
                }
                if (!dragged) {
                    sync_bezier_from_path(dw);
                }
                sp_docwin_inval_canvas_mac(dw);
                sp_layers_ui_refresh_mac();
                sp_state_set_status_notice(&s_state, "Pen knot added; Return commits.", 120u);
                sp_docwin_inval_status_mac(dw);
            } else {
                sp_state_set_status_notice(&s_state, "Path knot limit reached (32).", 120u);
                sp_docwin_inval_status_mac(dw);
            }
        }
        return;
    }
    if (s_state.active_tool == SP_TOOL_PATH_SELECT) {
        double zoom = (dw->zoom_pct > 0) ? (double)dw->zoom_pct : 100.0;
        float tol = (float)(800.0 / zoom);
        int which = -1, hit_k, moved = 0;
        if (tol < 4.0f) tol = 4.0f;
        sync_bezier_from_path(dw);
        hit_k = shui_bezier_hit_handle(&s_bezier, (float)dx, (float)dy, tol, &which);
        if (hit_k >= 0 && (which == 0 || which == 1)) {
            s_active_path_knot = hit_k;
            s_active_path_handle = which;
            while (StillDown()) {
                Point cur;
                int ex, ey;
                GetMouse(&cur);
                cur.h = (short)(cur.h - dw->ruler_offset);
                cur.v = (short)(cur.v - dw->ruler_offset);
                sp_docwin_view_to_doc(dw, cur.h, cur.v, &ex, &ey);
                (void)shui_bezier_move_handle(&s_bezier, hit_k, which, (float)ex, (float)ey);
                (void)sp_m10_path_move_handle(&s_path, hit_k,
                                              (which == 0) ? SP_M10_HANDLE_IN : SP_M10_HANDLE_OUT,
                                              (double)ex, (double)ey);
                sync_bezier_from_path(dw);
                sp_docwin_inval_canvas_mac(dw);
                sp_shell_handle_update_mac(dw->window);
                moved = 1;
            }
            if (moved) (void)commit_path_to_engine(dw, "Updating path...");
            return;
        }
        hit_k = shui_bezier_hit_knot(&s_bezier, (float)dx, (float)dy, tol);
        if (hit_k >= 0) {
            s_active_path_knot = hit_k;
            s_active_path_handle = -1;
            while (StillDown()) {
                Point cur;
                int ex, ey;
                GetMouse(&cur);
                cur.h = (short)(cur.h - dw->ruler_offset);
                cur.v = (short)(cur.v - dw->ruler_offset);
                sp_docwin_view_to_doc(dw, cur.h, cur.v, &ex, &ey);
                (void)shui_bezier_move_knot(&s_bezier, hit_k, (float)ex, (float)ey);
                (void)sp_m10_path_move_knot(&s_path, hit_k, (double)ex, (double)ey);
                sync_bezier_from_path(dw);
                sp_docwin_inval_canvas_mac(dw);
                sp_shell_handle_update_mac(dw->window);
                moved = 1;
            }
            if (moved) (void)commit_path_to_engine(dw, "Updating path...");
        }
        return;
    }
    if (s_state.active_tool == SP_TOOL_SHAPE_RECT ||
        s_state.active_tool == SP_TOOL_SHAPE_ELLIPSE ||
        s_state.active_tool == SP_TOOL_SHAPE_POLYGON ||
        s_state.active_tool == SP_TOOL_SHAPE_LINE) {
        Point prev = local, cur = local;
        int ex, ey, rx, ry, rw, rh, n = -1;
        int is_line = (s_state.active_tool == SP_TOOL_SHAPE_LINE);
        int is_oval = (s_state.active_tool == SP_TOOL_SHAPE_ELLIPSE);
        SpShapeSpec spec;
        if (is_line) sp_docwin_xor_line_mac(dw, local.h, local.v, prev.h, prev.v);
        else if (is_oval) sp_docwin_xor_oval_mac(dw, local.h, local.v, prev.h, prev.v);
        else sp_docwin_xor_rect_mac(dw, local.h, local.v, prev.h, prev.v);
        while (StillDown()) {
            GetMouse(&cur);
            cur.h = (short)(cur.h - dw->ruler_offset);
            cur.v = (short)(cur.v - dw->ruler_offset);
            if (cur.h != prev.h || cur.v != prev.v) {
                if (is_line) {
                    sp_docwin_xor_line_mac(dw, local.h, local.v, prev.h, prev.v);
                    sp_docwin_xor_line_mac(dw, local.h, local.v, cur.h, cur.v);
                } else if (is_oval) {
                    sp_docwin_xor_oval_mac(dw, local.h, local.v, prev.h, prev.v);
                    sp_docwin_xor_oval_mac(dw, local.h, local.v, cur.h, cur.v);
                } else {
                    sp_docwin_xor_rect_mac(dw, local.h, local.v, prev.h, prev.v);
                    sp_docwin_xor_rect_mac(dw, local.h, local.v, cur.h, cur.v);
                }
                prev = cur;
            }
        }
        if (is_line) sp_docwin_xor_line_mac(dw, local.h, local.v, prev.h, prev.v);
        else if (is_oval) sp_docwin_xor_oval_mac(dw, local.h, local.v, prev.h, prev.v);
        else sp_docwin_xor_rect_mac(dw, local.h, local.v, prev.h, prev.v);
        sp_docwin_view_to_doc(dw, prev.h, prev.v, &ex, &ey);
        sp_m10_shape_init(&spec);
        spec.has_fill = 1;
        memcpy(spec.fill_rgba, s_state.fg_rgba, 4u);
        spec.opacity_pct = (s_state.brush_opacity > 0) ? s_state.brush_opacity : 100;
        if (is_line) {
            spec.x1 = (double)dx;
            spec.y1 = (double)dy;
            spec.x2 = (double)ex;
            spec.y2 = (double)ey;
            spec.weight = 2.0;
            n = sp_m10_fmt_shape_line(&spec, s_studio_json, sizeof(s_studio_json));
        } else if (sp_normalize_doc_rect(dx, dy, ex, ey, s_state.doc_w, s_state.doc_h,
                                         &rx, &ry, &rw, &rh)) {
            spec.x = (double)rx;
            spec.y = (double)ry;
            spec.w = (double)rw;
            spec.h = (double)rh;
            if (s_state.active_tool == SP_TOOL_SHAPE_RECT) {
                n = sp_m10_fmt_shape_rect(&spec, s_studio_json, sizeof(s_studio_json));
            } else if (s_state.active_tool == SP_TOOL_SHAPE_ELLIPSE) {
                n = sp_m10_fmt_shape_ellipse(&spec, s_studio_json, sizeof(s_studio_json));
            } else {
                spec.sides = 6;
                spec.star_ratio_pct = 100;
                n = sp_m10_fmt_shape_polygon(&spec, s_studio_json, sizeof(s_studio_json));
            }
        }
        if (n > 0) (void)submit_exec_json(s_studio_json, (uint32_t)n, "Creating shape...");
        return;
    }
    if (s_state.active_tool == SP_TOOL_MAGIC_ERASER) {
        int cx, cy, n;
        uint64_t lid = (s_state.selected_layer < s_state.layer_count)
                           ? s_state.layers[s_state.selected_layer].id : 0u;
        if (dw->is_engine_doc && s_state.selected_layer < s_state.layer_count &&
            sp_layer_is_non_raster(&s_state.layers[s_state.selected_layer])) {
            sp_state_set_status_notice(&s_state, "Select a raster layer to erase.", 180u);
            sp_docwin_inval_status_mac(dw);
            return;
        }
        sp_clamp_doc_point(dx, dy, s_state.doc_w, s_state.doc_h, &cx, &cy);
        n = sp_wire_fmt_paint_magic_erase(s_req_json, sizeof(s_req_json), lid,
                                          cx, cy, s_state.wand_tolerance,
                                          s_state.wand_contiguous,
                                          s_state.marquee_anti_alias,
                                          s_state.brush_opacity);
        if (n > 0 && submit_exec_json(s_req_json, (uint32_t)n, "Magic Eraser...")) {
            mark_overlay_dirty(0);
        }
        return;
    }
    {
        const char *rcmd = retouch_tool_cmd(s_state.active_tool);
        if (rcmd) {
            Point prev = local;
            uint64_t lid = (s_state.selected_layer < s_state.layer_count)
                               ? s_state.layers[s_state.selected_layer].id : 0u;
            SpPaintStrokeOpts opts;
            int n;
            /* Option-click sets clone/healing source crosshair instead of painting. */
            if ((s_state.active_tool == SP_TOOL_CLONE_STAMP ||
                 s_state.active_tool == SP_TOOL_HEALING) &&
                (modifiers & optionKey) != 0u) {
                int cx, cy;
                sp_clamp_doc_point(dx, dy, s_state.doc_w, s_state.doc_h, &cx, &cy);
                s_state.clone_src_set = 1;
                s_state.clone_src_x = cx;
                s_state.clone_src_y = cy;
                sync_clone_source_into_overlay(dw);
                sp_state_set_status_notice(&s_state, "Clone source set.", 120u);
                sp_docwin_inval_canvas_mac(dw);
                sp_docwin_inval_status_mac(dw);
                sp_tools_ui_refresh_mac(&s_state);
                return;
            }
            if (!dw->is_engine_doc) {
                sp_state_set_status_notice(
                    &s_state,
                    (s_hybrid_online && s_hybrid.open_ok && s_engine_phase != SP_EP_READY)
                        ? "Creating document; wait..."
                        : "Engine offline; connect to edit.",
                    180u);
                sp_docwin_inval_status_mac(dw);
                return;
            }
            if (dw->is_engine_doc && s_engine_phase != SP_EP_READY) {
                sp_state_set_status(&s_state, "Engine busy; wait before painting.");
                sp_docwin_inval_status_mac(dw);
                return;
            }
            if (dw->is_engine_doc && s_state.selected_layer < s_state.layer_count &&
                sp_layer_is_non_raster(&s_state.layers[s_state.selected_layer])) {
                sp_state_set_status_notice(&s_state, "Select a raster layer to paint.", 180u);
                sp_docwin_inval_status_mac(dw);
                return;
            }
            if (s_state.active_tool == SP_TOOL_CLONE_STAMP && !s_state.clone_src_set) {
                sp_state_set_status_notice(&s_state, "Option-click to set clone source.", 180u);
                sp_docwin_inval_status_mac(dw);
                return;
            }
            sp_docwin_draw_drag_dot_mac(dw, local.h, local.v, s_state.brush_size, s_state.fg_rgba);
            sp_stroke_collector_init(&s_stroke_col, dx, dy);
            while (StillDown()) {
                Point cur;
                GetMouse(&cur);
                cur.h = (short)(cur.h - dw->ruler_offset);
                cur.v = (short)(cur.v - dw->ruler_offset);
                if (cur.h != prev.h || cur.v != prev.v) {
                    int ndx, ndy;
                    sp_docwin_draw_drag_seg_mac(dw, prev.h, prev.v, cur.h, cur.v,
                                                s_state.brush_size, s_state.fg_rgba);
                    sp_docwin_view_to_doc(dw, cur.h, cur.v, &ndx, &ndy);
                    sp_stroke_collector_push(&s_stroke_col, ndx, ndy);
                    prev = cur;
                }
            }
            sp_stroke_collector_finish(&s_stroke_col);
            sp_paint_stroke_opts_from_state(&s_state, lid, &opts);
            n = sp_wire_fmt_paint_tool_stroke(s_req_json, sizeof(s_req_json),
                                              rcmd, &opts, s_stroke_col.pts, s_stroke_col.count);
            if (n > 0 && submit_exec_json(s_req_json, (uint32_t)n, sp_tool_name(s_state.active_tool))) {
                mark_overlay_dirty(0);
            }
            sp_shell_refresh_all_mac();
            return;
        }
    }
}

static void on_key(void *user, int ch, unsigned modifiers)
{
    SpDocWindow *dw = sp_shell_active_doc_mac();
    (void)user;
    if (s_state.in_modal || s_state.pending_op != SP_PEND_NONE) return;
    if (s_state.transform_active && dw && dw->is_engine_doc) {
        if (ch == 13 || ch == 3) {
            int n = sp_wire_fmt_transform_commit(s_req_json, sizeof(s_req_json));
            if (n > 0 && submit_exec_json(s_req_json, (uint32_t)n, "Applying transform...")) {
                s_pending_inspect_refresh = 1;
                s_pending_inspect_slot = sp_shell_active_doc_idx_mac();
                s_pending_inspect_handle = dw->engine_handle;
            }
            s_state.transform_active = 0;
            sp_state_reset_transform(&s_state);
            s_tx_has_base = 0;
            s_overlay_tx_preview_pending = 0;
            mark_overlay_dirty(1);
            sp_docwin_inval_canvas_mac(dw);
            sp_docwin_inval_status_mac(dw);
            return;
        }
        if (ch == 27 || ((modifiers & cmdKey) && ch == '.')) {
            int n = sp_wire_fmt_transform_cancel(s_req_json, sizeof(s_req_json));
            if (n > 0) (void)submit_exec_json(s_req_json, (uint32_t)n, "Canceling transform...");
            s_state.transform_active = 0;
            sp_state_reset_transform(&s_state);
            s_tx_has_base = 0;
            s_overlay_tx_preview_pending = 0;
            mark_overlay_dirty(1);
            sp_state_set_status_notice(&s_state, "Free Transform canceled.", 90u);
            sp_docwin_inval_canvas_mac(dw);
            sp_docwin_inval_status_mac(dw);
            return;
        }
    }
    if (s_state.active_tool == SP_TOOL_PEN && s_path.knot_count > 0) {
        if (ch == 13 || ch == 3) {
            (void)commit_path_to_engine(dw, "Committing path...");
            return;
        }
        if (ch == 27 || ((modifiers & cmdKey) && ch == '.')) {
            sp_m10_path_clear(&s_path);
            s_active_path_knot = -1;
            s_active_path_handle = -1;
            sync_bezier_from_path(dw);
            sp_state_set_status_notice(&s_state, "Work path cleared.", 90u);
            if (dw) sp_docwin_inval_canvas_mac(dw);
            sp_layers_ui_refresh_mac();
            return;
        }
    }
    if (s_state.active_tool == SP_TOOL_POLYGON_LASSO && sp_state_poly_count(&s_state) > 0u) {
        if (ch == 13 || ch == 3) {
            submit_polygon_lasso(dw);
            return;
        }
        if (ch == 27 || ((modifiers & cmdKey) && ch == '.')) {
            sp_state_poly_reset(&s_state);
            shui_poly_reset(&s_gesture);
            sp_state_set_status_notice(&s_state, "Polygon Lasso canceled.", 90u);
            if (dw) sp_docwin_inval_canvas_mac(dw);
            sp_tools_ui_refresh_mac(&s_state);
            return;
        }
    }
    if (dw && dw->crop.active) {
        if (ch == 13 || ch == 3) {
            SpCropState saved_crop = dw->crop;
            int n = sp_crop_fmt_exec(&dw->crop, s_req_json, sizeof(s_req_json));
            if (n > 0 && submit_exec_json(s_req_json, (uint32_t)n, "Cropping...")) {
                dw->crop.active = 0;
                if (s_state.has_selection) s_pending_sel_refresh = 1;
            } else {
                dw->crop = saved_crop;
            }
            sp_docwin_inval_canvas_mac(dw);
            sp_docwin_inval_status_mac(dw);
            return;
        }
        if (ch == 27 || ((modifiers & cmdKey) && ch == '.')) {
            dw->crop.active = 0;
            sp_state_set_status(&s_state, "Crop canceled.");
            sp_docwin_inval_canvas_mac(dw);
            return;
        }
    }
    if ((modifiers & shiftKey) != 0 && (modifiers & cmdKey) == 0) {
        int lc = (ch >= 'A' && ch <= 'Z') ? (ch - 'A' + 'a') : ch;
        int match = 0;
        SpTool base_tool = s_state.active_tool;
        switch (lc) {
        case 'v': base_tool = SP_TOOL_MOVE; match = 1; break;
        case 'm': base_tool = SP_TOOL_MARQUEE_RECT; match = 1; break;
        case 'l': base_tool = SP_TOOL_LASSO; match = 1; break;
        case 'w': base_tool = SP_TOOL_MAGIC_WAND; match = 1; break;
        case 'c': base_tool = SP_TOOL_CROP; match = 1; break;
        case 'b': base_tool = SP_TOOL_BRUSH; match = 1; break;
        case 'e': base_tool = SP_TOOL_ERASER; match = 1; break;
        case 'g': base_tool = SP_TOOL_BUCKET; match = 1; break;
        case 'i': base_tool = SP_TOOL_EYEDROPPER; match = 1; break;
        case 't': base_tool = SP_TOOL_TYPE; match = 1; break;
        case 'h': base_tool = SP_TOOL_HAND; match = 1; break;
        case 'z': base_tool = SP_TOOL_ZOOM; match = 1; break;
        default: break;
        }
        if (match) {
            if (sp_tool_group_id(s_state.active_tool) == sp_tool_group_id(base_tool)) {
                s_state.active_tool = sp_tool_cycle_group(s_state.active_tool);
            } else {
                s_state.active_tool = base_tool;
            }
            sp_tools_ui_note_tool_mac(s_state.active_tool);
            sp_state_set_status_notice(&s_state, sp_tool_name(s_state.active_tool), 90u);
            sp_shell_refresh_all_mac();
            return;
        }
    }
    if ((modifiers & cmdKey) == 0 && (ch == '[' || ch == ']')) {
        double next_sz = shui_step_brush_size((double)s_state.brush_size,
                                              (ch == ']') ? 1 : -1,
                                              1.0, (double)SP_BRUSH_MAX);
        char msg[48];
        s_state.brush_size = (int)(next_sz + 0.5);
        s_gesture.brush_size = (double)s_state.brush_size;
        snprintf(msg, sizeof(msg), "Brush size: %d px", s_state.brush_size);
        sp_state_set_status_notice(&s_state, msg, 90u);
        sp_tools_ui_refresh_mac(&s_state);
        if (dw) sp_docwin_inval_status_mac(dw);
        return;
    }
    if ((modifiers & cmdKey) == 0 && ch >= '0' && ch <= '9') {
        SpTool t = s_state.active_tool;
        int is_tool_op = (t == SP_TOOL_BRUSH || t == SP_TOOL_ERASER ||
                          t == SP_TOOL_GRADIENT ||
                          (t >= SP_TOOL_PENCIL && t <= SP_TOOL_COLOR_REPLACE));
        if (is_tool_op) {
            int op = shui_key_to_opacity((char)ch);
            if (op > 0) {
                char msg[48];
                if (t == SP_TOOL_GRADIENT) s_state.gradient_opacity = op;
                else s_state.brush_opacity = op;
                s_gesture.opacity_pct = (uint8_t)op;
                snprintf(msg, sizeof(msg), "Tool opacity: %d%%", op);
                sp_state_set_status_notice(&s_state, msg, 90u);
                sp_tools_ui_refresh_mac(&s_state);
                if (dw) sp_docwin_inval_status_mac(dw);
                return;
            }
        }
    }
    {
        int mapped = sp_state_map_shortcut_key(&s_state, ch,
                                               (modifiers & cmdKey) != 0, 0);
        if (mapped != 0) on_command(NULL, mapped);
    }
}

/* --- Centralized SheepHybridPump() event demultiplexer --- */

static void pump_on_tile_frame(void *user, uint32_t viewport_gen, uint32_t tile_seq,
                               const uint8_t *pixels, uint32_t byte_len)
{
    SpPumpCtx *pctx = (SpPumpCtx *)user;
    if (pctx) {
        pctx->saw_event = 1;
        pctx->delay = 1u;
    }
    (void)on_tile_frame(NULL, viewport_gen, tile_seq, pixels, byte_len);
}

static unsigned handle_caps_reply(const uint8_t *data, uint32_t byte_len)
{
    if (sp_wire_parse_caps((const char *)data, (size_t)byte_len, &s_caps)) s_caps_ok = 1;
    if (shui_parse_ui_ops((const char *)data, (size_t)byte_len, &s_ui_ops) == SHUI_OK) {
        s_ui_ops_ok = 1;
    } else {
        s_ui_ops_ok = 0;
    }
    if (s_ui_ops_ok && s_ui_ops.ui_manifest != 0u) {
        uint32_t mreq_id = 0u;
        if (SheepHybridSubmit(&s_hybrid, SheepHybridMacTransport(), 0u, 0u,
                              (uint32_t)s_ui_ops.ui_manifest, 0u, 0u, &mreq_id)) {
            s_active_req_id = mreq_id;
            s_engine_phase = SP_EP_UI_MANIFEST_WAIT;
            s_phase_start_ticks = TickCount();
            return 1u;
        }
    }
    sp_schema_init(&s_schema);
    start_schema_fetch(0u);
    return 1u;
}

static unsigned handle_ui_manifest_reply(const uint8_t *data, uint32_t byte_len)
{
    ShuiErr merr = shui_parse_manifest((const char *)data, (size_t)byte_len,
                                       &s_ui_manifest,
                                       s_ui_manifest_err, sizeof(s_ui_manifest_err));
    s_ui_manifest_bytes = byte_len;
    s_ui_manifest_ok = (merr == SHUI_OK) ? 1 : 0;
    if (merr != SHUI_OK && s_ui_manifest_err[0] == '\0') {
        snprintf(s_ui_manifest_err, sizeof(s_ui_manifest_err), "%s", shui_err_name(merr));
    }
    sp_schema_init(&s_schema);
    start_schema_fetch(0u);
    return 1u;
}

static unsigned handle_schema_reply(const uint8_t *data, uint32_t byte_len)
{
    uint32_t next_off = 0;
    int has_more = 0;
    if (byte_len <= sizeof(s_resp_buf) &&
        sp_schema_parse_page(&s_schema, (const char *)data, (size_t)byte_len,
                             &next_off, &has_more) && has_more) {
        start_schema_fetch(next_off);
        return 1u;
    }
    rebuild_menus_from_schema();
    s_engine_phase = SP_EP_READY;
    {
        int had_reconnect = s_reconnected_with_docs;
        if (s_reconnected_with_docs) {
            s_reconnected_with_docs = 0;
            sp_state_set_status(&s_state, "Reconnected. Re-open documents to continue editing.");
        } else {
            sp_state_set_status(&s_state, use_shm_surface() ? "Engine 1.1 ready." : "Engine 1.0 ready.");
        }
        if (s_open_after_connect && s_open_ref != 0) {
            s_open_after_connect = 0;
            begin_open_stream();
            return 1u;
        }
        if (!had_reconnect) {
            (void)promote_startup_placeholder_to_engine_doc();
        }
    }
    sp_shell_refresh_all_mac();
    return (s_engine_phase != SP_EP_READY) ? 1u : 10u;
}

static unsigned handle_sel_outline_reply(uint32_t doc_rev, const uint8_t *data, uint32_t byte_len)
{
    SpDocWindow *rdw = resolve_live_slot(s_active_doc_slot_req, s_active_doc_handle_req, NULL);
    s_stale_rev_retries = 0;
    if (rdw) {
        sp_sync_broker_rev(&rdw->engine_rev, s_active_doc_handle_req, doc_rev);
        (void)sp_wire_parse_selection_outline((const char *)data, (size_t)byte_len, &rdw->sel_outline);
        sp_docwin_inval_canvas_mac(rdw);
        sp_docwin_inval_status_mac(rdw);
    }
    s_engine_phase = SP_EP_READY;
    return 1u;
}

static unsigned handle_thumb_reply(uint32_t doc_rev, const uint8_t *data, uint32_t byte_len)
{
    SpDocWindow *rdw = resolve_live_slot(s_active_doc_slot_req, s_thumb_req_handle, NULL);
    int is_active_doc = (rdw != NULL &&
                         s_active_doc_slot_req == sp_shell_active_doc_idx_mac());
    ShuiThumbHdr hdr;
    if (rdw) {
        /* Every OP_SUBMIT bumps broker doc_revs[handle]. */
        sp_sync_broker_rev(&rdw->engine_rev, s_thumb_req_handle, doc_rev);
    }
    if (!is_active_doc) {
        /* Ignore stale reply for closed or background doc to prevent cross-doc poisoning. */
        s_thumb_req_kind = 0;
        s_engine_phase = SP_EP_READY;
        return 1u;
    }
    if (shui_thumb_decode_hdr(data, (size_t)byte_len, &hdr) == SHUI_OK &&
        hdr.w > 0u && hdr.h > 0u && hdr.w <= 64u && hdr.h <= 64u) {
        const uint8_t *rgba = data + SHUI_THUMB_HDR_BYTES;
        if (s_thumb_req_kind == 1) {
            if (ensure_thumb_gworld(&s_minimap_gw, &s_minimap_w, &s_minimap_h,
                                    (int)hdr.w, (int)hdr.h)) {
                PixMapHandle pm = GetGWorldPixMap(s_minimap_gw);
                if (pm && LockPixels(pm)) {
                    uint8_t *base = (uint8_t *)GetPixBaseAddr(pm);
                    size_t stride = (size_t)((*pm)->rowBytes & 0x3FFFu);
                    if (base && stride >= (size_t)hdr.w * 4u) {
                        sp_rgba8_to_qd_argb(rgba, base, hdr.w, hdr.h, stride, 0u, 0u);
                    }
                    UnlockPixels(pm);
                }
                (void)sp_thumb_cache_set_minimap(&s_state.thumbs, s_thumb_req_rev, hdr.w, hdr.h);
                sp_docwin_set_extra_gworld_bytes_mac(s_state.thumbs.thumb_bytes);
                sp_info_ui_set_minimap_mac(s_minimap_gw, (int)hdr.w, (int)hdr.h, s_thumb_req_rev);
                sp_info_ui_refresh_mac(&s_state);
            }
            s_minimap_done_rev = s_thumb_req_rev;
            s_minimap_done_handle = s_thumb_req_handle;
        } else if (s_thumb_req_kind == 2) {
            uint32_t i;
            int slot = -1;
            for (i = 0; i < s_state.layer_count && i < SP_MAX_LAYERS; ++i) {
                if (s_state.layers[i].id == s_thumb_req_lid) { slot = (int)i; break; }
            }
            if (slot >= 0 && hdr.w <= 32u && hdr.h <= 32u &&
                ensure_thumb_gworld(&s_lthumb_gw[slot], &s_lthumb_w[slot], &s_lthumb_h[slot],
                                    (int)hdr.w, (int)hdr.h)) {
                PixMapHandle pm = GetGWorldPixMap(s_lthumb_gw[slot]);
                if (pm && LockPixels(pm)) {
                    uint8_t *base = (uint8_t *)GetPixBaseAddr(pm);
                    size_t stride = (size_t)((*pm)->rowBytes & 0x3FFFu);
                    if (base && stride >= (size_t)hdr.w * 4u) {
                        sp_rgba8_to_qd_argb(rgba, base, hdr.w, hdr.h, stride, 0u, 0u);
                    }
                    UnlockPixels(pm);
                }
                s_lthumb_id[slot] = s_thumb_req_lid;
                s_lthumb_rev[slot] = s_thumb_req_rev;
                (void)sp_thumb_cache_set_layer(&s_state.thumbs, (uint32_t)slot,
                                               s_thumb_req_lid, s_thumb_req_rev, hdr.w, hdr.h);
                sp_docwin_set_extra_gworld_bytes_mac(s_state.thumbs.thumb_bytes);
                sp_layers_ui_set_thumb_mac(s_thumb_req_lid, s_lthumb_gw[slot],
                                           (int)hdr.w, (int)hdr.h);
                sp_layers_ui_refresh_mac();
            }
        }
    } else {
        /* Mark attempted so a malformed/empty thumbnail never spins in a retry loop. */
        if (s_thumb_req_kind == 1) {
            s_minimap_done_rev = s_thumb_req_rev;
            s_minimap_done_handle = s_thumb_req_handle;
        } else if (s_thumb_req_kind == 2) {
            uint32_t i;
            for (i = 0; i < s_state.layer_count && i < SP_MAX_LAYERS; ++i) {
                if (s_state.layers[i].id == s_thumb_req_lid) {
                    s_lthumb_id[i] = s_thumb_req_lid;
                    s_lthumb_rev[i] = s_thumb_req_rev;
                    break;
                }
            }
        }
    }
    s_thumb_req_kind = 0;
    s_engine_phase = SP_EP_READY;
    return 1u;
}

static unsigned handle_overlay_reply(uint32_t doc_rev, const uint8_t *data, uint32_t byte_len)
{
    SpDocWindow *rdw = resolve_live_slot(s_active_doc_slot_req, s_overlay_req_handle, NULL);
    int is_active_doc = (rdw != NULL &&
                         s_active_doc_slot_req == sp_shell_active_doc_idx_mac());
    if (rdw) {
        /* Always keep broker doc_revs in lockstep on every SH_EVT_JOB_REPLY. */
        sp_sync_broker_rev(&rdw->engine_rev, s_overlay_req_handle, doc_rev);
    }
    if (!is_active_doc) {
        /* Ignore stale reply for closed or background doc to prevent cross-doc poisoning. */
        s_overlay_req_handle = 0u;
        s_engine_phase = SP_EP_READY;
        return 1u;
    }
    if (byte_len > 0u && byte_len <= SHUI_OVERLAY_MAX_BYTES &&
        shui_overlay_parse(&s_overlay, (const char *)data, (size_t)byte_len) == SHUI_OVL_OK) {
        if (!s_state.guides_visible) {
            s_overlay.guide_count = 0u;
        }
        if (s_state.clone_src_set && !s_overlay.clone_source.present) {
            s_overlay.clone_source.present = 1u;
            s_overlay.clone_source.active = 1u;
            s_overlay.clone_source.x = (double)s_state.clone_src_x;
            s_overlay.clone_source.y = (double)s_state.clone_src_y;
            s_overlay.clone_source.has_radius = 1u;
            s_overlay.clone_source.radius = (double)s_state.brush_size * 0.5;
        }
        sp_docwin_set_overlay_mac(s_overlay_req_handle, &s_overlay, &s_gesture);
        sp_docwin_inval_canvas_mac(rdw);
    }
    s_overlay_done_handle = s_overlay_req_handle;
    s_overlay_done_rev = s_state.doc_rev;
    s_overlay_dirty = 0;
    s_overlay_req_handle = 0u;
    s_engine_phase = SP_EP_READY;
    return 1u;
}

static unsigned handle_submit_reply(uint32_t doc_rev, const uint8_t *data, uint32_t byte_len)
{
    SpEditReplyInfo erep;
    SpInspectInfo info;
    SpAppState *rst = NULL;
    SpDocWindow *rdw = NULL;
    int got_inspect, got_edit, is_hist_reply = 0, is_sample_reply = 0;
    int was_color_sample = s_pending_color_sample;

    if (s_active_edit_op == SP_OP_DOC_CLOSE) {
        s_pending_color_sample = 0;
        s_engine_phase = SP_EP_READY;
        return 1u;
    }
    s_pending_color_sample = 0;
    s_stale_rev_retries = 0;
    got_inspect = sp_wire_parse_inspect((const char *)data, (size_t)byte_len, &info);
    got_edit = sp_wire_parse_edit_reply((const char *)data, (size_t)byte_len, &erep);
    if (!got_inspect && was_color_sample) {
        uint8_t srgba[4];
        int sx = 0, sy = 0;
        if (sp_wire_parse_color_sample((const char *)data, (size_t)byte_len,
                                       srgba, &sx, &sy)) {
            SpAppState *tst = NULL;
            (void)resolve_live_slot(s_active_doc_slot_req, s_active_doc_handle_req, &tst);
            if (!tst) tst = &s_state;
            memcpy(tst->sample_rgba, srgba, 4);
            tst->has_sample = 1;
            tst->cursor_doc_x = sx;
            tst->cursor_doc_y = sy;
            tst->has_cursor = 1;
            if (s_sample_target_bg) {
                memcpy(tst->bg_rgba, srgba, 4);
            } else {
                memcpy(tst->fg_rgba, srgba, 4);
                memcpy(tst->brush_rgba, srgba, 4);
            }
            is_sample_reply = 1;
            s_active_edit_needs_inspect = 0;
        }
    }
    if (!got_inspect && !is_sample_reply) {
        SpLevelsHistogram hist;
        if (sp_levels_parse_histogram((const char *)data, (size_t)byte_len, &hist)) {
            sp_info_ui_set_histogram_mac(&hist);
            if (s_pending_hist_for_modal != 0) {
                is_hist_reply = 1;
                if (s_pending_hist_for_modal == 1) sp_levels_supply_histogram_mac(&hist);
                else if (s_pending_hist_for_modal == 2) sp_curves_supply_histogram_mac(&hist);
            } else {
                is_hist_reply = 1;
                sp_info_ui_refresh_mac(rst ? rst : &s_state);
            }
        }
    }
    rdw = resolve_live_slot(s_active_doc_slot_req, s_active_doc_handle_req, &rst);
    if (rdw) {
        /* Always track broker doc_revs (rep.d2), never engine.rs JSON revision! */
        sp_sync_broker_rev(&rdw->engine_rev, s_active_doc_handle_req, doc_rev);
    }
    if (rst) {
        (void)sp_state_finish_pending(rst, s_active_req_id, s_active_edit_ui_rev,
                                      got_edit || got_inspect || is_hist_reply || is_sample_reply);
    }
    s_engine_phase = SP_EP_READY;
    if (is_sample_reply) {
        SpAppState *tst = rst ? rst : &s_state;
        sp_tools_ui_refresh_mac(tst);
        sp_color_ui_refresh_mac(tst);
        sp_info_ui_refresh_mac(tst);
        return 1u;
    }
    if (is_hist_reply) {
        return 1u;
    }
    if (!got_inspect && s_pending_action_op != 0) {
        int aop = s_pending_action_op;
        int aslot = s_pending_action_slot;
        uint32_t ahandle = s_pending_action_handle;
        s_pending_action_op = 0;
        s_pending_action_slot = -1;
        s_pending_action_handle = 0u;
        if (rdw != NULL && ahandle == rdw->engine_handle &&
            aslot == sp_shell_active_doc_idx_mac()) {
            if (sp_m10_actions_parse_reply(&s_actions, (const char *)data,
                                           (size_t)byte_len) == 0) {
                if (aop == 1) {
                    s_actions.recording = 1;
                    s_action_ui.recording = 1u;
                    sp_state_set_status_notice(rst ? rst : &s_state, "Recording action...", 180u);
                } else if (aop == 2) {
                    int ln;
                    s_actions.recording = 0;
                    s_action_ui.recording = 0u;
                    ln = sp_m10_fmt_action_list(s_req_json, sizeof(s_req_json));
                    if (ln > 0 &&
                        submit_exec_json_or_queue(s_req_json, (uint32_t)ln,
                                                  "Loading action steps...", 0) &&
                        s_engine_phase != SP_EP_READY) {
                        s_pending_action_op = 3;
                        s_pending_action_slot = aslot;
                        s_pending_action_handle = ahandle;
                    }
                } else if (aop == 3) {
                    sync_action_ui_from_model();
                    if (s_actions.truncated) {
                        sp_state_set_status_notice(rst ? rst : &s_state,
                                                   "Action list truncated (max 64).", 180u);
                    } else {
                        char abuf[64];
                        snprintf(abuf, sizeof(abuf), "Recorded %d action step(s).",
                                 s_actions.step_count);
                        sp_state_set_status_notice(rst ? rst : &s_state, abuf, 180u);
                    }
                }
            } else {
                if (aop == 1) {
                    s_actions.recording = 0;
                    s_action_ui.recording = 0u;
                }
                sp_state_set_status_notice(rst ? rst : &s_state, "Action reply error.", 180u);
            }
            sp_layers_ui_refresh_mac();
            sp_docwin_inval_status_mac(rdw);
        } else if (aop == 1) {
            s_actions.recording = 0;
            s_action_ui.recording = 0u;
            sp_layers_ui_refresh_mac();
        }
        return 1u;
    }
    if (!got_inspect && s_pending_path_overlay) {
        s_pending_path_overlay = 0;
        mark_overlay_dirty(0);
    }
    if (got_inspect) {
        int was_new = s_pending_new_doc_name;
        int was_alloc = s_pending_new_doc_allocated;
        int is_pure_inspect = (s_active_edit_op == SP_OP_INSPECT);
        s_active_edit_needs_inspect = 0;
        s_pending_new_doc_name = 0;
        s_pending_new_doc_slot = -1;
        s_pending_new_doc_allocated = 0;
        if (!rdw || !rst) {
            /* Target slot was closed or replaced while op was in flight! */
            if (was_new && info.handle != 0u) queue_doc_close(info.handle);
            s_pending_sel_refresh = 0;
            s_pending_inspect_refresh = 0;
            s_pending_inspect_slot = -1;
            s_pending_inspect_handle = 0u;
            (void)was_alloc;
            return 1u;
        }
        {
            uint32_t vp_gen = 0;
            uint32_t old_w = rst->doc_w;
            uint32_t old_h = rst->doc_h;
            int dims_changed;
            int ants_cleared;
            const char *use_name = was_new
                ? (s_nd_model.name[0] ? s_nd_model.name : "Untitled.pcraft")
                : rst->doc_name;
            int is_active = (s_active_doc_slot_req == sp_shell_active_doc_idx_mac());
            rdw->engine_handle = info.handle;
            sp_sync_broker_rev(&rdw->engine_rev, s_active_doc_handle_req, doc_rev);
            rdw->is_engine_doc = 1;
            sp_state_apply_inspect_ex(rst, &info, use_name, is_pure_inspect ? 1 : 0);
            if (s_pending_add_adj_kind >= 0 &&
                s_pending_add_adj_slot == s_active_doc_slot_req &&
                s_pending_add_adj_handle == info.handle) {
                if (rst->selected_layer < rst->layer_count &&
                    rst->layers[rst->selected_layer].is_adjustment) {
                    record_adj_kind(info.handle, rst->layers[rst->selected_layer].id,
                                    (SpAdjLayerKind)s_pending_add_adj_kind);
                }
                s_pending_add_adj_kind = -1;
                s_pending_add_adj_slot = -1;
                s_pending_add_adj_handle = 0u;
            }
            dims_changed = (!was_new && (info.width != old_w || info.height != old_h));
            ants_cleared = sp_docwin_sync_selection_from_inspect(rdw, info.has_selection);
            if (was_new) {
                rst->dirty = 0;
                sp_docwin_set_title_mac(rdw, use_name);
                rebuild_menus_from_schema();
            } else if (!is_pure_inspect) {
                rst->dirty = 1;
            }
            if (dims_changed) {
                sp_docwin_clear_checkerboard_mac(rdw);
            }
            sp_docwin_sync_scrollbars_mac(rdw, rst);
            if (is_active) {
                if (dims_changed || ants_cleared) {
                    sp_docwin_inval_canvas_mac(rdw);
                    sp_docwin_inval_status_mac(rdw);
                }
                if (use_shm_surface()) {
                    (void)ensure_doc_surface(rdw);
                    rdw->surface_dirty = 1;
                } else {
                    if (SheepHybridOpenViewport(&s_hybrid, SheepHybridMacTransport(),
                                                (uint16_t)((info.width > 65535u) ? 65535u : info.width),
                                                (uint16_t)((info.height > 65535u) ? 65535u : info.height),
                                                SH_TILE_SIZE, SP_APP_TILE_MAX_INFLIGHT, &vp_gen)) {
                        rdw->viewport_gen = vp_gen;
                    } else {
                        rdw->viewport_gen = s_hybrid.viewport_gen;
                    }
                    queue_all_visible(rdw);
                }
                if (!info.has_selection) {
                    s_pending_sel_refresh = 0;
                } else if (s_pending_sel_refresh) {
                    s_pending_sel_refresh = 0;
                    request_selection_outline_for_slot(s_active_doc_slot_req, info.handle);
                }
                sp_layers_ui_sync_mac(rst);
                sp_layers_ui_refresh_mac();
                sp_props_ui_refresh_mac();
                /* Fix run6 minor note #1: immediately repaint Navigator & Info when dims change or info_dirty. */
                sp_info_ui_refresh_mac(rst);
                sp_state_clear_info_dirty(rst);
                sp_docwin_inval_status_mac(rdw);
                sp_shell_sync_menus_mac();
                mark_overlay_dirty(was_new ? 1 : 0);
            } else {
                rdw->gw_has_pixels = 0;
                s_pending_sel_refresh = 0;
            }
            if (s_pending_inspect_slot == s_active_doc_slot_req &&
                s_pending_inspect_handle == info.handle) {
                s_pending_inspect_refresh = 0;
                s_pending_inspect_slot = -1;
                s_pending_inspect_handle = 0u;
            }
        }
    } else if (got_edit && rdw && rst) {
        int is_active = (s_active_doc_slot_req == sp_shell_active_doc_idx_mac());
        int need_insp = s_active_edit_needs_inspect ||
                        (s_pending_inspect_refresh &&
                         s_pending_inspect_slot == s_active_doc_slot_req &&
                         s_pending_inspect_handle == rdw->engine_handle);
        s_active_edit_needs_inspect = 0;
        if (s_active_edit_op == SP_OP_APPLY_STROKE) {
            s_clear_ink_on_tile_idle = 1;
            s_clear_ink_slot = s_active_doc_slot_req;
            s_clear_ink_rev = s_active_edit_ui_rev;
        }
        if (need_insp) {
            int islot = s_active_doc_slot_req;
            uint32_t ih = rdw->engine_handle;
            s_pending_inspect_refresh = 0;
            s_pending_inspect_slot = -1;
            s_pending_inspect_handle = 0u;
            if (!is_active) rdw->gw_has_pixels = 0;
            /* Skip redundant dirty-rect tile queue: OP_INSPECT clears inflight
               and queues full visible viewport tiles on reply. */
            if (resolve_live_slot(islot, ih, NULL)) {
                (void)submit_op_for_slot(islot, SP_OP_INSPECT, NULL, 0, NULL, 0);
            }
        } else {
            if (is_active) {
                if (erep.has_dirty_rect) {
                    queue_visible_for_doc(rdw, erep.dirty_rect[0], erep.dirty_rect[1],
                                          erep.dirty_rect[2], erep.dirty_rect[3]);
                } else {
                    queue_all_visible(rdw);
                }
            } else {
                rdw->gw_has_pixels = 0;
            }
            if (s_pending_sel_refresh && is_active) {
                s_pending_sel_refresh = 0;
                request_selection_outline_for_slot(s_active_doc_slot_req, rdw->engine_handle);
            } else if (s_pending_sel_refresh) {
                s_pending_sel_refresh = 0;
            }
        }
    } else {
        int need_insp = s_active_edit_needs_inspect;
        s_active_edit_needs_inspect = 0;
        s_pending_sel_refresh = 0;
        if (need_insp && rdw && resolve_live_slot(s_active_doc_slot_req, rdw->engine_handle, NULL)) {
            (void)submit_op_for_slot(s_active_doc_slot_req, SP_OP_INSPECT, NULL, 0, NULL, 0);
        } else {
            s_pending_inspect_refresh = 0;
            s_pending_inspect_slot = -1;
            s_pending_inspect_handle = 0u;
            if (rdw && s_active_doc_slot_req == sp_shell_active_doc_idx_mac()) {
                queue_all_visible(rdw);
            }
        }
    }
    return 1u;
}

static void pump_on_job_reply(void *user, uint32_t request_id, uint32_t doc_rev,
                              const uint8_t *data, uint32_t byte_len)
{
    SpPumpCtx *pctx = (SpPumpCtx *)user;
    if (request_id != s_active_req_id) return;
    if (pctx) pctx->saw_event = 1;
    switch (s_engine_phase) {
    case SP_EP_CAPS_WAIT:
        if (pctx) pctx->delay = handle_caps_reply(data, byte_len);
        else (void)handle_caps_reply(data, byte_len);
        break;
    case SP_EP_UI_MANIFEST_WAIT:
        if (pctx) pctx->delay = handle_ui_manifest_reply(data, byte_len);
        else (void)handle_ui_manifest_reply(data, byte_len);
        break;
    case SP_EP_SCHEMA_WAIT:
        if (pctx) pctx->delay = handle_schema_reply(data, byte_len);
        else (void)handle_schema_reply(data, byte_len);
        break;
    case SP_EP_SEL_OUTLINE_WAIT:
        if (pctx) pctx->delay = handle_sel_outline_reply(doc_rev, data, byte_len);
        else (void)handle_sel_outline_reply(doc_rev, data, byte_len);
        break;
    case SP_EP_SUBMIT_WAIT:
        if (pctx) pctx->delay = handle_submit_reply(doc_rev, data, byte_len);
        else (void)handle_submit_reply(doc_rev, data, byte_len);
        break;
    case SP_EP_THUMB_WAIT:
        if (pctx) pctx->delay = handle_thumb_reply(doc_rev, data, byte_len);
        else (void)handle_thumb_reply(doc_rev, data, byte_len);
        break;
    case SP_EP_OVERLAY_WAIT:
        if (pctx) pctx->delay = handle_overlay_reply(doc_rev, data, byte_len);
        else (void)handle_overlay_reply(doc_rev, data, byte_len);
        break;
    default:
        break;
    }
}

static void pump_on_job_error(void *user, uint32_t request_id,
                              uint16_t err_code, uint32_t detail)
{
    SpPumpCtx *pctx = (SpPumpCtx *)user;
    (void)detail;
    if (pctx) pctx->saw_event = 1;
    switch (s_engine_phase) {
    case SP_EP_CAPS_WAIT:
        s_engine_phase = SP_EP_OFFLINE;
        if (pctx) pctx->delay = 30u;
        break;
    case SP_EP_UI_MANIFEST_WAIT:
        s_ui_manifest_ok = 0;
        snprintf(s_ui_manifest_err, sizeof(s_ui_manifest_err), "OP_UI_MANIFEST error");
        sp_schema_init(&s_schema);
        start_schema_fetch(0u);
        if (pctx) pctx->delay = 1u;
        break;
    case SP_EP_SCHEMA_WAIT:
        s_engine_phase = SP_EP_READY;
        if (pctx) pctx->delay = 10u;
        break;
    case SP_EP_SEL_OUTLINE_WAIT:
        if (request_id != s_active_req_id) return;
        if (err_code == SH_ERR_STALE_REV && s_active_edit_op != SP_OP_INSPECT &&
            s_active_doc_slot_req >= 0 && s_active_doc_handle_req != 0u &&
            resolve_live_slot(s_active_doc_slot_req, s_active_doc_handle_req, NULL)) {
            if (s_stale_rev_retries < 2) {
                s_stale_rev_retries++;
                s_pending_inspect_refresh = 1;
                s_pending_inspect_slot = s_active_doc_slot_req;
                s_pending_inspect_handle = s_active_doc_handle_req;
            } else {
                sp_state_set_status(&s_state, "Revision desync persisted; please reopen document.");
            }
        }
        s_engine_phase = SP_EP_READY;
        sp_shell_refresh_all_mac();
        if (pctx) pctx->delay = 10u;
        break;
    case SP_EP_SUBMIT_WAIT:
        if (request_id != s_active_req_id) return;
        if (s_active_edit_op != SP_OP_DOC_CLOSE) {
            SpAppState *rst = NULL;
            char emsg[SP_STATUS_MAX];
            (void)resolve_live_slot(s_active_doc_slot_req, 0u, &rst);
            (void)sp_state_finish_pending(rst ? rst : &s_state, s_active_req_id,
                                          rst ? rst->doc_rev : s_state.doc_rev, 0);
            clear_pending_submit_flags(1);
            s_studio_op_err = 1;
            if ((int16_t)err_code < 0) {
                snprintf(emsg, sizeof(emsg), "Engine error (engine %d); edits preserved.",
                         (int)(int16_t)err_code);
            } else {
                format_hybrid_err(emsg, sizeof(emsg), "Engine error", err_code);
            }
            sp_state_set_status(rst ? rst : &s_state, emsg);
        }
        if (err_code == SH_ERR_STALE_REV && s_active_edit_op != SP_OP_INSPECT &&
            s_active_doc_slot_req >= 0 && s_active_doc_handle_req != 0u &&
            resolve_live_slot(s_active_doc_slot_req, s_active_doc_handle_req, NULL)) {
            if (s_stale_rev_retries < 2) {
                s_stale_rev_retries++;
                s_pending_inspect_refresh = 1;
                s_pending_inspect_slot = s_active_doc_slot_req;
                s_pending_inspect_handle = s_active_doc_handle_req;
            } else {
                SpAppState *rst = NULL;
                (void)resolve_live_slot(s_active_doc_slot_req, s_active_doc_handle_req, &rst);
                sp_state_set_status(rst ? rst : &s_state,
                                    "Revision desync persisted; please reopen document.");
            }
        }
        s_engine_phase = SP_EP_READY;
        sp_shell_refresh_all_mac();
        if (pctx) pctx->delay = 10u;
        break;
    case SP_EP_THUMB_WAIT:
        if (s_active_doc_slot_req == sp_shell_active_doc_idx_mac()) {
            if (s_thumb_req_kind == 1) {
                s_minimap_done_rev = s_thumb_req_rev;
                s_minimap_done_handle = s_thumb_req_handle;
            } else if (s_thumb_req_kind == 2) {
                uint32_t i;
                for (i = 0; i < s_state.layer_count && i < SP_MAX_LAYERS; ++i) {
                    if (s_state.layers[i].id == s_thumb_req_lid) {
                        s_lthumb_id[i] = s_thumb_req_lid;
                        s_lthumb_rev[i] = s_thumb_req_rev;
                        break;
                    }
                }
            }
        }
        s_thumb_req_kind = 0;
        s_studio_op_err = 1;
        s_engine_phase = SP_EP_READY;
        if (pctx) pctx->delay = 2u;
        break;
    case SP_EP_OVERLAY_WAIT:
        if (s_active_doc_slot_req == sp_shell_active_doc_idx_mac()) {
            s_overlay_done_handle = s_overlay_req_handle;
            s_overlay_done_rev = s_state.doc_rev;
            s_overlay_dirty = 0;
        }
        s_overlay_req_handle = 0u;
        s_engine_phase = SP_EP_READY;
        if (pctx) pctx->delay = 2u;
        break;
    default:
        break;
    }
}

static void pump_on_session_closed(void *user, uint16_t err_code)
{
    SpPumpCtx *pctx = (SpPumpCtx *)user;
    (void)err_code;
    if (pctx) {
        pctx->saw_event = 1;
        pctx->session_closed = 1;
    }
    switch (s_engine_phase) {
    case SP_EP_CAPS_WAIT:
        s_hybrid_online = 0;
        s_engine_phase = SP_EP_OFFLINE;
        if (pctx) pctx->delay = 30u;
        break;
    case SP_EP_UI_MANIFEST_WAIT:
        s_ui_manifest_ok = 0;
        snprintf(s_ui_manifest_err, sizeof(s_ui_manifest_err), "Session closed");
        (void)invalidate_all_engine_handles();
        s_hybrid_online = 0;
        s_engine_phase = SP_EP_OFFLINE;
        sp_shell_refresh_all_mac();
        if (pctx) pctx->delay = 30u;
        break;
    case SP_EP_SCHEMA_WAIT:
        s_engine_phase = SP_EP_READY;
        if (pctx) pctx->delay = 10u;
        break;
    case SP_EP_SEL_OUTLINE_WAIT:
        invalidate_all_engine_handles();
        s_hybrid_online = 0;
        s_engine_phase = SP_EP_OFFLINE;
        sp_shell_refresh_all_mac();
        if (pctx) pctx->delay = 10u;
        break;
    case SP_EP_SUBMIT_WAIT:
        if (s_active_edit_op != SP_OP_DOC_CLOSE) {
            SpAppState *rst = NULL;
            (void)resolve_live_slot(s_active_doc_slot_req, 0u, &rst);
            (void)sp_state_finish_pending(rst ? rst : &s_state, s_active_req_id,
                                          rst ? rst->doc_rev : s_state.doc_rev, 0);
            sp_state_set_status(rst ? rst : &s_state,
                                "Engine error (SESSION_CLOSED); edits preserved.");
        }
        s_studio_op_err = 1;
        invalidate_all_engine_handles();
        s_hybrid_online = 0;
        s_engine_phase = SP_EP_OFFLINE;
        sp_shell_refresh_all_mac();
        if (pctx) pctx->delay = 10u;
        break;
    case SP_EP_THUMB_WAIT:
        s_studio_op_err = 1;
        (void)invalidate_all_engine_handles();
        s_hybrid_online = 0;
        s_thumb_req_kind = 0;
        s_engine_phase = SP_EP_OFFLINE;
        sp_shell_refresh_all_mac();
        if (pctx) pctx->delay = 30u;
        break;
    case SP_EP_OVERLAY_WAIT:
        (void)invalidate_all_engine_handles();
        s_hybrid_online = 0;
        s_overlay_req_handle = 0u;
        s_engine_phase = SP_EP_OFFLINE;
        sp_shell_refresh_all_mac();
        if (pctx) pctx->delay = 30u;
        break;
    default:
        (void)invalidate_all_engine_handles();
        s_hybrid_online = 0;
        s_engine_phase = SP_EP_OFFLINE;
        sp_shell_refresh_all_mac();
        if (pctx) pctx->delay = 30u;
        break;
    }
}

static int pump_events(SpPumpCtx *pctx)
{
    SheepHybridEventHandlers handlers;
    uint32_t handled = 0u;
    memset(&handlers, 0, sizeof(handlers));
    handlers.on_job_reply = pump_on_job_reply;
    handlers.on_job_error = pump_on_job_error;
    handlers.on_tile_frame = pump_on_tile_frame;
    handlers.on_session_closed = pump_on_session_closed;
    handlers.user_ctx = pctx;
    if (pctx) {
        pctx->delay = 1u;
        pctx->saw_event = 0;
        pctx->session_closed = 0;
    }
    return SheepHybridPump(&s_hybrid, SheepHybridMacTransport(),
                           s_tile_buf, (uint32_t)sizeof(s_tile_buf),
                           &handlers, &handled);
}

/* --- Cooperative engine state machine --- */

static unsigned step_engine_idle(void *user)
{
    SpDocWindow *dw = sp_shell_active_doc_mac();
    SpPumpCtx pctx;
    (void)user;

    if (!s_recovered_once) {
        s_recovered_once = 1;
        run_recovery_check();
        start_hybrid_connect_ex(0);
    }
    {
        ULONGINT now_t = (ULONGINT)TickCount();
        if (s_last_status_tick != 0u && s_state.status_sticky_ticks > 0u) {
            uint32_t dt = (uint32_t)(now_t - s_last_status_tick);
            if (dt > 0u) {
                sp_state_tick_status(&s_state, dt);
                if (s_state.status_sticky_ticks == 0u && dw) {
                    sp_docwin_inval_status_mac(dw);
                }
            }
        }
        s_last_status_tick = now_t;
    }
    if (!s_in_preview_modal && !sp_state_should_poll_idle(&s_state)) {
        return 30u;
    }

    switch (s_engine_phase) {
    case SP_EP_OPENING: {
        unsigned delay = SheepHybridStep(&s_hybrid, SheepHybridMacTransport());
        if (s_hybrid.state == SH_STATE_READY) {
            uint32_t req_id = 0;
            if (SheepHybridSubmit(&s_hybrid, SheepHybridMacTransport(), 0u, 0u, SP_OP_CAPS, 0u, 0u, &req_id)) {
                s_active_req_id = req_id;
                s_engine_phase = SP_EP_CAPS_WAIT;
                s_phase_start_ticks = TickCount();
                return 1u;
            }
            s_engine_phase = SP_EP_READY;
        } else if (s_hybrid.state == SH_STATE_FAILED) {
            close_open_file();
            s_engine_phase = SP_EP_OFFLINE;
            s_hybrid_online = 0;
            sp_state_set_status(&s_state, "Engine connection failed.");
            sp_shell_refresh_all_mac();
            return 30u;
        }
        return delay;
    }
    case SP_EP_CAPS_WAIT:
        if (pump_events(&pctx) != 0) {
            if (!pctx.session_closed) {
                s_engine_phase = SP_EP_OFFLINE;
            }
            return pctx.session_closed ? pctx.delay : 30u;
        }
        return pctx.saw_event ? pctx.delay : 2u;

    case SP_EP_UI_MANIFEST_WAIT:
        if ((uint32_t)(TickCount() - s_phase_start_ticks) >= (15u * 60u)) {
            s_ui_manifest_ok = 0;
            snprintf(s_ui_manifest_err, sizeof(s_ui_manifest_err), "OP_UI_MANIFEST timeout");
            sp_schema_init(&s_schema);
            start_schema_fetch(0u);
            return 1u;
        }
        if (pump_events(&pctx) != 0) {
            if (pctx.session_closed) return pctx.delay;
            s_ui_manifest_ok = 0;
            format_hybrid_err(s_ui_manifest_err, sizeof(s_ui_manifest_err),
                              "Manifest poll error", s_hybrid.last_err_code);
            sp_schema_init(&s_schema);
            start_schema_fetch(0u);
            return 1u;
        }
        return pctx.saw_event ? pctx.delay : 1u;

    case SP_EP_SCHEMA_WAIT:
        if (pump_events(&pctx) != 0) {
            if (!pctx.session_closed) s_engine_phase = SP_EP_READY;
            return 10u;
        }
        return pctx.saw_event ? pctx.delay : 1u;

    case SP_EP_OPEN_UPLOAD: {
        uint32_t rem = s_open_eof - s_open_offset;
        SheepHybridStreamRc rc;
        if (rem == 0) {
            close_open_file();
            s_engine_phase = SP_EP_OPEN_COMMIT;
            s_phase_start_ticks = TickCount();
            return 1u;
        }
        if (!s_open_chunk_staged) {
            uint32_t max_c = s_stream.max_chunk_bytes ? s_stream.max_chunk_bytes : SH_MAX_CHUNK;
            LONGINT want = (LONGINT)((rem > max_c) ? max_c : rem);
            LONGINT got = want;
            OSErr e = FSRead(s_open_ref, &got, s_hybrid.chunk_buf);
            if ((e != noErr && !(e == eofErr && got == want)) || got <= 0) {
                close_open_file();
                (void)SheepHybridStreamCancel(&s_stream, &s_hybrid, SheepHybridMacTransport(), NULL);
                (void)sp_state_finish_pending(&s_state, s_state.pending_req_id, s_state.doc_rev, 0);
                s_engine_phase = s_hybrid.open_ok ? SP_EP_READY : SP_EP_OFFLINE;
                return 10u;
            }
            s_open_chunk_len = (uint32_t)got;
            s_open_chunk_staged = 1;
        }
        rc = SheepHybridStreamUploadChunk(&s_stream, &s_hybrid, SheepHybridMacTransport(),
                                          s_hybrid.chunk_buf, s_open_chunk_len, NULL);
        if (rc == SH_STREAM_RC_PENDING) return 1u;
        if (rc == SH_STREAM_RC_ERROR) {
            close_open_file();
            (void)SheepHybridStreamCancel(&s_stream, &s_hybrid, SheepHybridMacTransport(), NULL);
            (void)sp_state_finish_pending(&s_state, s_state.pending_req_id, s_state.doc_rev, 0);
            s_engine_phase = s_hybrid.open_ok ? SP_EP_READY : SP_EP_OFFLINE;
            sp_state_set_status(&s_state, "Stream import failed; doc unchanged.");
            sp_shell_refresh_all_mac();
            return 10u;
        }
        s_open_offset += s_open_chunk_len;
        s_open_chunk_staged = 0;
        s_open_chunk_len = 0;
        return 1u;
    }

    case SP_EP_OPEN_COMMIT: {
        uint32_t resp_len = 0, vp_gen = 0;
        SheepHybridStreamRc rc;
        SpInspectInfo info;
        SpAppState *ost = NULL;
        SpDocWindow *odw;
        rc = SheepHybridStreamUploadCommit(&s_stream, &s_hybrid, SheepHybridMacTransport(),
                                           s_resp_buf, (uint32_t)sizeof(s_resp_buf), &resp_len);
        if (rc == SH_STREAM_RC_PENDING) return 2u;
        odw = resolve_live_slot(s_open_doc_slot, 0u, &ost);
        if (ost) {
            (void)sp_state_finish_pending(ost, ost->pending_req_id, ost->doc_rev, rc == SH_STREAM_RC_OK);
        }
        if (rc != SH_STREAM_RC_OK || !sp_wire_parse_inspect((const char *)s_resp_buf, (size_t)resp_len, &info)) {
            if (s_open_allocated_slot && s_open_doc_slot >= 0) {
                sp_shell_close_doc_slot_mac((uint32_t)s_open_doc_slot);
            }
            s_open_doc_slot = -1;
            s_open_allocated_slot = 0;
            s_engine_phase = s_hybrid.open_ok ? SP_EP_READY : SP_EP_OFFLINE;
            sp_state_set_status(&s_state, "Decode failed; document unchanged.");
            sp_shell_refresh_all_mac();
            return 10u;
        }
        if (!odw || !ost) {
            /* User closed the target slot while import was committing: release engine handle! */
            queue_doc_close(info.handle);
            s_open_doc_slot = -1;
            s_open_allocated_slot = 0;
            s_engine_phase = SP_EP_READY;
            return 1u;
        }
        sp_state_apply_inspect(ost, &info, s_open_name);
        sp_docwin_set_title_mac(odw, s_open_name);
        odw->engine_handle = info.handle;
        odw->engine_rev = 0u; /* StreamCommit does not bump broker doc_revs. */
        odw->is_engine_doc = 1;
        odw->crop.active = 0;
        odw->zoom_pct = 100;
        odw->scale_num = 1; odw->scale_den = 1;
        sp_docwin_sync_scrollbars_mac(odw, ost);
        if (use_shm_surface()) {
            (void)ensure_doc_surface(odw);
            odw->surface_dirty = 1;
        } else if (SheepHybridOpenViewport(&s_hybrid, SheepHybridMacTransport(),
                                    (uint16_t)((info.width > 65535u) ? 65535u : info.width),
                                    (uint16_t)((info.height > 65535u) ? 65535u : info.height),
                                    SH_TILE_SIZE, SP_APP_TILE_MAX_INFLIGHT, &vp_gen)) {
            odw->viewport_gen = vp_gen;
            if (s_open_doc_slot == sp_shell_active_doc_idx_mac()) {
                queue_all_visible(odw);
            }
        }
        s_open_doc_slot = -1;
        s_open_allocated_slot = 0;
        s_engine_phase = SP_EP_READY;
        rebuild_menus_from_schema();
        sp_shell_refresh_all_mac();
        return 1u;
    }

    case SP_EP_SEL_OUTLINE_WAIT:
        if (pump_events(&pctx) != 0) {
            if (pctx.session_closed) return pctx.delay;
            {
                char emsg[SP_STATUS_MAX];
                format_hybrid_err(emsg, sizeof(emsg), "Selection outline error", s_hybrid.last_err_code);
                s_engine_phase = (s_hybrid.last_err_code == SH_ERR_WORKER_EXITED ||
                                  s_hybrid.last_err_code == SH_ERR_WORKER_TRAP)
                    ? SP_EP_OFFLINE : SP_EP_READY;
                sp_state_set_status(&s_state, emsg);
                sp_shell_refresh_all_mac();
                return 10u;
            }
        }
        if (pctx.saw_event) return pctx.delay;
        if ((uint32_t)(TickCount() - s_phase_start_ticks) >= SP_EDIT_TIMEOUT_TICKS) {
            s_engine_phase = SP_EP_READY;
            sp_state_set_status(&s_state, "Selection outline timed out.");
            if (dw) sp_docwin_inval_status_mac(dw);
        }
        return 1u;

    case SP_EP_SUBMIT_WAIT:
        if (pump_events(&pctx) != 0) {
            if (pctx.session_closed) return pctx.delay;
            {
                int fatal = (s_hybrid.last_err_code == SH_ERR_WORKER_EXITED ||
                             s_hybrid.last_err_code == SH_ERR_WORKER_TRAP ||
                             s_hybrid.last_err_code == SH_ERR_INTERNAL ||
                             s_hybrid.last_err_code == SH_ERR_OVERFLOW);
                if (s_active_edit_op != SP_OP_DOC_CLOSE) {
                    SpAppState *rst = NULL;
                    char emsg[SP_STATUS_MAX];
                    (void)resolve_live_slot(s_active_doc_slot_req, 0u, &rst);
                    (void)sp_state_finish_pending(rst ? rst : &s_state, s_active_req_id,
                                                  rst ? rst->doc_rev : s_state.doc_rev, 0);
                    clear_pending_submit_flags(1);
                    s_studio_op_err = 1;
                    format_hybrid_err(emsg, sizeof(emsg), "Engine error", s_hybrid.last_err_code);
                    sp_state_set_status(rst ? rst : &s_state, emsg);
                }
                if (fatal) {
                    invalidate_all_engine_handles();
                    s_engine_phase = SP_EP_OFFLINE;
                } else {
                    s_engine_phase = SP_EP_READY;
                }
                sp_shell_refresh_all_mac();
                return fatal ? 30u : 10u;
            }
        }
        if (pctx.saw_event) return pctx.delay;
        if ((uint32_t)(TickCount() - s_phase_start_ticks) >= SP_EDIT_TIMEOUT_TICKS) {
            if (s_active_edit_op != SP_OP_DOC_CLOSE) {
                SpAppState *rst = NULL;
                (void)resolve_live_slot(s_active_doc_slot_req, 0u, &rst);
                (void)sp_state_finish_pending(rst ? rst : &s_state, s_active_req_id,
                                              rst ? rst->doc_rev : s_state.doc_rev, 0);
                clear_pending_submit_flags(1);
                s_studio_op_err = 1;
                sp_state_set_status(rst ? rst : &s_state, "Operation timed out.");
            }
            s_engine_phase = SP_EP_READY;
            sp_shell_refresh_all_mac();
        }
        return 1u;

    case SP_EP_SAVE_WAIT_CREDIT: {
        uint32_t val = 0, seq = 0;
        uint8_t zero_sha[32];
        SheepHybridStreamRc src = SheepHybridStreamDownloadPoll(&s_stream, &s_hybrid, SheepHybridMacTransport(),
                                                                s_hybrid.chunk_buf, SH_MAX_CHUNK, &val, &seq);
        if (src == SH_STREAM_RC_PENDING) return 1u;
        if (src != SH_STREAM_RC_CREDIT) { abort_active_save("Save/Export stream failed."); return 10u; }
        s_save_total = val;
        memset(zero_sha, 0, sizeof(zero_sha));
        s_journal_folder.vref = s_save_vref;
        s_journal_folder.dir_id = s_save_par_id;
        if (sp_journal_begin(&s_save_tx, &kMacJournalIO, "vol", s_save_vref, s_save_par_id,
                             s_save_name, s_save_rev, (uint64_t)s_save_total, zero_sha,
                             mac_next_nonce()) != SP_JE_OK) {
            abort_active_save("Could not start Save journal.");
            return 10u;
        }
        s_save_tx_started = 1;
        s_engine_phase = SP_EP_SAVE_STREAM;
        return 1u;
    }

    case SP_EP_SAVE_STREAM: {
        uint32_t chunk_len = 0, seq = 0;
        SheepHybridStreamRc src;
        if (s_save_grant_pending) {
            src = SheepHybridStreamDownloadGrant(&s_stream, &s_hybrid, SheepHybridMacTransport(), 1u, NULL);
            if (src == SH_STREAM_RC_PENDING) return 1u;
            if (src == SH_STREAM_RC_ERROR) { abort_active_save("Flow control error."); return 10u; }
            s_save_grant_pending = 0;
        }
        if (s_save_offset >= s_save_total) { s_engine_phase = SP_EP_SAVE_COMMIT; return 1u; }
        src = SheepHybridStreamDownloadPoll(&s_stream, &s_hybrid, SheepHybridMacTransport(),
                                            s_hybrid.chunk_buf, SH_MAX_CHUNK, &chunk_len, &seq);
        if (src == SH_STREAM_RC_PENDING) return 1u;
        if (src != SH_STREAM_RC_CHUNK) { abort_active_save("Save/Export failed."); return 10u; }
        if (sp_journal_write_chunk(&s_save_tx, &kMacJournalIO,
                                   (uint64_t)s_save_offset, s_hybrid.chunk_buf, chunk_len) != SP_JE_OK) {
            /* Keep s_save_tx_started=1 so abort_active_save runs sp_journal_abort_worker
               immediately and clears the flag itself. */
            abort_active_save("Disk write failed. Rolled back.");
            return 10u;
        }
        s_save_offset += chunk_len;
        if (s_save_offset >= s_save_total) { s_engine_phase = SP_EP_SAVE_COMMIT; return 1u; }
        if (s_stream.inflight_consumed > 0) {
            if (SheepHybridStreamDownloadGrant(&s_stream, &s_hybrid, SheepHybridMacTransport(), 1u, NULL) == SH_STREAM_RC_PENDING) {
                s_save_grant_pending = 1;
            }
        }
        return 1u;
    }

    case SP_EP_SAVE_COMMIT: {
        uint8_t verified_sha[32];
        SpJournalReconcileReport rrep;
        SpAppState *sst = NULL;
        int rc;
        SheepHybridStreamRc src = SheepHybridStreamDownloadCommit(&s_stream, &s_hybrid, SheepHybridMacTransport(), verified_sha);
        if (src == SH_STREAM_RC_PENDING) return 1u;
        if (src != SH_STREAM_RC_OK) { abort_active_save("Save SHA-256 check failed."); return 10u; }
        (void)resolve_live_slot(s_save_doc_slot, s_save_doc_handle, &sst);
        if (!sst) sst = &s_state;
        rc = sp_journal_set_expected_sha256(&s_save_tx, &kMacJournalIO, verified_sha);
        if (rc == SP_JE_OK) rc = sp_journal_verify(&s_save_tx, &kMacJournalIO);
        if (rc == SP_JE_OK) rc = sp_journal_commit(&s_save_tx, &kMacJournalIO, sst->doc_rev, &sst->dirty, &rrep);
        s_save_tx_started = 0;
        (void)sp_state_finish_pending(sst, sst->pending_req_id, sst->doc_rev, rc == SP_JE_OK);
        s_save_doc_slot = -1;
        s_save_doc_handle = 0u;
        s_engine_phase = s_hybrid.open_ok ? SP_EP_READY : SP_EP_OFFLINE;
        if (rc == SP_JE_OK) sp_state_note_save_copy_done(sst, s_save_rev);
        else sp_state_set_status(sst, "Save commit failed; edits preserved.");
        sp_shell_refresh_all_mac();
        return 10u;
    }

    case SP_EP_DRAIN_TILES:
        if (dw && dw->inflight.count > 0 &&
            (uint32_t)(TickCount() - s_phase_start_ticks) < SP_EDIT_TIMEOUT_TICKS) {
            (void)pump_events(&pctx);
            return 1u;
        }
        if (dw && dw->inflight.count > 0) {
            sp_docwin_reset_tiles(dw);
        }
        if (s_deferred_op == SP_DEF_OPEN) { s_deferred_op = SP_DEF_NONE; begin_open_stream(); }
        else if (s_deferred_op == SP_DEF_SAVE) { s_deferred_op = SP_DEF_NONE; begin_save_stream(); }
        else { s_engine_phase = SP_EP_READY; }
        return 1u;

    case SP_EP_THUMB_WAIT: {
        if ((uint32_t)(TickCount() - s_phase_start_ticks) >= (10u * 60u)) {
            if (s_thumb_req_kind == 1 &&
                s_active_doc_slot_req == sp_shell_active_doc_idx_mac()) {
                s_minimap_done_rev = s_thumb_req_rev;
                s_minimap_done_handle = s_thumb_req_handle;
            } else if (s_thumb_req_kind == 2 &&
                       s_active_doc_slot_req == sp_shell_active_doc_idx_mac()) {
                uint32_t i;
                for (i = 0; i < s_state.layer_count && i < SP_MAX_LAYERS; ++i) {
                    if (s_state.layers[i].id == s_thumb_req_lid) {
                        s_lthumb_id[i] = s_thumb_req_lid;
                        s_lthumb_rev[i] = s_thumb_req_rev;
                        break;
                    }
                }
            }
            s_thumb_req_kind = 0;
            s_studio_op_err = 1;
            s_engine_phase = SP_EP_READY;
            return 1u;
        }
        if (pump_events(&pctx) != 0) {
            if (pctx.session_closed) return pctx.delay;
            s_studio_op_err = 1;
            if (s_hybrid.last_err_code == SH_ERR_WORKER_EXITED ||
                s_hybrid.last_err_code == SH_ERR_WORKER_TRAP) {
                (void)invalidate_all_engine_handles();
                s_hybrid_online = 0;
                s_thumb_req_kind = 0;
                s_engine_phase = SP_EP_OFFLINE;
                sp_shell_refresh_all_mac();
                return 30u;
            }
            s_thumb_req_kind = 0;
            s_engine_phase = SP_EP_READY;
            return 2u;
        }
        return pctx.saw_event ? pctx.delay : 1u;
    }

    case SP_EP_OVERLAY_WAIT: {
        if ((uint32_t)(TickCount() - s_phase_start_ticks) >= (10u * 60u)) {
            if (s_active_doc_slot_req == sp_shell_active_doc_idx_mac()) {
                s_overlay_done_handle = s_overlay_req_handle;
                s_overlay_done_rev = s_state.doc_rev;
                s_overlay_dirty = 0;
            }
            s_overlay_req_handle = 0u;
            s_engine_phase = SP_EP_READY;
            return 2u;
        }
        if (pump_events(&pctx) != 0) {
            if (pctx.session_closed) return pctx.delay;
            if (s_hybrid.last_err_code == SH_ERR_WORKER_EXITED ||
                s_hybrid.last_err_code == SH_ERR_WORKER_TRAP) {
                (void)invalidate_all_engine_handles();
                s_hybrid_online = 0;
                s_overlay_req_handle = 0u;
                s_engine_phase = SP_EP_OFFLINE;
                sp_shell_refresh_all_mac();
                return 30u;
            }
            if (s_active_doc_slot_req == sp_shell_active_doc_idx_mac()) {
                s_overlay_done_handle = s_overlay_req_handle;
                s_overlay_done_rev = s_state.doc_rev;
                s_overlay_dirty = 0;
            }
            s_overlay_req_handle = 0u;
            s_engine_phase = SP_EP_READY;
            return 2u;
        }
        return pctx.saw_event ? pctx.delay : 1u;
    }

    case SP_EP_READY:
        if (flush_doc_close_queue()) {
            return 1u;
        }
        if (s_exec_q_count > 0) {
            SpPendingExec pe;
            if (exec_queue_pop(&pe) && resolve_live_slot(pe.slot, pe.handle, NULL)) {
                s_pending_new_doc_name = pe.is_new_doc;
                s_pending_new_doc_slot = pe.slot;
                s_pending_new_doc_allocated = pe.is_new_alloc;
                if (!submit_op_for_slot(pe.slot, SP_OP_EXEC, pe.json, pe.len,
                                        pe.msg[0] ? pe.msg : NULL, 1)) {
                    if (pe.is_new_doc) {
                        if (pe.is_new_alloc && pe.slot >= 0) {
                            sp_shell_close_doc_slot_mac((uint32_t)pe.slot);
                        }
                        s_pending_new_doc_name = 0;
                        s_pending_new_doc_slot = -1;
                        s_pending_new_doc_allocated = 0;
                        sp_shell_refresh_all_mac();
                    }
                } else {
                    s_active_edit_needs_inspect = pe.needs_inspect;
                }
                return 1u;
            }
            return 1u;
        }
        if (s_deferred_op == SP_DEF_SAVE) {
            SpDocWindow *sdw = resolve_live_slot(s_save_doc_slot, s_save_doc_handle, NULL);
            if (sdw && sdw->inflight.count > 0) {
                sdw->tile_q_head = sdw->tile_q_tail;
                s_engine_phase = SP_EP_DRAIN_TILES;
                s_phase_start_ticks = TickCount();
                return 1u;
            }
            s_deferred_op = SP_DEF_NONE;
            begin_save_stream();
            return 1u;
        }
        if (s_pending_promote_refresh) {
            int pslot = s_pending_promote_slot;
            uint32_t ph = s_pending_promote_handle;
            SpDocWindow *pdw = resolve_live_slot(pslot, ph, NULL);
            s_pending_promote_refresh = 0;
            s_pending_promote_slot = -1;
            s_pending_promote_handle = 0u;
            if (pdw && pslot == sp_shell_active_doc_idx_mac()) {
                refresh_promoted_doc(pslot, pdw, 1);
            }
        }
        if (s_pending_preview_clear) {
            int pslot = s_pending_preview_slot;
            uint32_t ph = s_pending_preview_handle;
            s_pending_preview_clear = 0;
            s_pending_preview_slot = -1;
            s_pending_preview_handle = 0u;
            if (resolve_live_slot(pslot, ph, NULL)) {
                static const char kClearJson[] = "{\"cmd\":\"preview.clear\",\"params\":{}}";
                submit_op_for_slot(pslot, SP_OP_EXEC, kClearJson, (uint32_t)(sizeof(kClearJson) - 1u), NULL, 0);
                return 1u;
            }
        }
        if (s_pending_inspect_refresh) {
            int islot = s_pending_inspect_slot;
            uint32_t ih = s_pending_inspect_handle;
            s_pending_inspect_refresh = 0;
            s_pending_inspect_slot = -1;
            s_pending_inspect_handle = 0u;
            if (resolve_live_slot(islot, ih, NULL)) {
                submit_op_for_slot(islot, SP_OP_INSPECT, NULL, 0, NULL, 0);
                return 1u;
            }
        }
        if (s_deferred_inspect_tick != 0u &&
            (int32_t)((uint32_t)TickCount() - s_deferred_inspect_tick) >= 0) {
            int dslot = s_deferred_inspect_slot;
            uint32_t dh = s_deferred_inspect_handle;
            s_deferred_inspect_tick = 0u;
            s_deferred_inspect_slot = -1;
            s_deferred_inspect_handle = 0u;
            if (resolve_live_slot(dslot, dh, NULL)) {
                submit_op_for_slot(dslot, SP_OP_INSPECT, NULL, 0, NULL, 0);
                return 1u;
            }
        }
        if (s_pending_op_valid) {
            flush_pending_opacity();
            if (s_engine_phase != SP_EP_READY) return 1u;
        }
        /* Animate classic 8-phase QuickDraw marching ants every ~7 ticks without invalidating palettes. */
        if (dw && dw->sel_outline.has_selection && dw->sel_outline.seg_count > 0 &&
            !s_state.in_modal && (uint32_t)(TickCount() - s_ants_ticks) >= 7u) {
            s_ants_ticks = TickCount();
            dw->sel_phase = (dw->sel_phase + 1) & 7;
            sp_docwin_draw_marching_ants_mac(dw);
        }
        if (use_shm_surface()) {
            (void)pump_doc_surface(dw);
        } else {
            if (dw && dw->inflight.count > 0) {
                uint32_t wait_t = 0;
                if (pump_events(&pctx) != 0) {
                    if (!pctx.session_closed) sp_docwin_reset_tiles(dw);
                    return 10u;
                }
                if (sp_tile_ring_oldest_wait(&dw->inflight, (uint32_t)TickCount(), &wait_t) &&
                    wait_t >= SH_DEFAULT_REPLY_TIMEOUT_TICKS) {
                    sp_docwin_reset_tiles(dw);
                    return 10u;
                }
            }
        }
        if (s_overlay_tx_preview_pending && s_state.transform_active && dw && dw->is_engine_doc) {
            double sx_tot = s_tx_has_base ? s_tx_base_delta.sx : (double)(s_state.tx_sx_pct > 0 ? s_state.tx_sx_pct : 100) / 100.0;
            double sy_tot = s_tx_has_base ? s_tx_base_delta.sy : (double)(s_state.tx_sy_pct > 0 ? s_state.tx_sy_pct : 100) / 100.0;
            double dx_tot = s_tx_has_base ? s_tx_base_delta.dx : (double)s_state.tx_dx;
            double dy_tot = s_tx_has_base ? s_tx_base_delta.dy : (double)s_state.tx_dy;
            double ang_tot = s_tx_has_base ? s_tx_base_delta.angle_deg : (double)s_state.tx_angle_tenth_deg / 10.0;
            int n = sp_wire_fmt_transform_preview(
                s_req_json, sizeof(s_req_json),
                sx_tot, sy_tot, ang_tot, 0.0, 0.0,
                dx_tot, dy_tot, s_state.tx_flip_h, s_state.tx_flip_v);
            s_overlay_tx_preview_pending = 0;
            if (n > 0 && submit_exec_json(s_req_json, (uint32_t)n, NULL)) {
                mark_overlay_dirty(0);
                return 1u;
            }
        }
        if (use_shm_surface()) {
            if (dw && !dw->surface_dirty) {
                if (!maybe_start_next_thumbnail(dw)) {
                    maybe_start_overlay_fetch(dw);
                }
            }
            return (dw && (dw->surface_dirty || s_overlay_dirty ||
                           s_overlay_tx_preview_pending ||
                           (dw->sel_outline.has_selection && dw->sel_outline.seg_count > 0)))
                ? 2u : SheepHybridIdleDelayTicks(&s_hybrid, 0);
        }
        pump_tile_requests(dw);
        if (dw && dw->inflight.count == 0 && dw->tile_q_head == dw->tile_q_tail) {
            if (!maybe_start_next_thumbnail(dw)) {
                maybe_start_overlay_fetch(dw);
            }
        }
        return (dw && (dw->inflight.count > 0 || s_overlay_dirty ||
                       s_overlay_tx_preview_pending ||
                       (dw->sel_outline.has_selection && dw->sel_outline.seg_count > 0)))
            ? 2u : SheepHybridIdleDelayTicks(&s_hybrid, 0);

    case SP_EP_OFFLINE:
    default:
        return 30u;
    }
}

static void on_dispose(void *user)
{
    (void)user;
    s_state.closing = 1;
    close_open_file();
    dispose_thumb_gworlds();
    if (s_save_tx_started) {
        SpJournalReconcileReport rrep;
        (void)sp_journal_abort_worker(&s_save_tx, &kMacJournalIO, s_state.doc_rev, &s_state.dirty, &rrep);
        s_save_tx_started = 0;
    }
    if (s_hybrid_online) {
        SheepHybridClose(&s_hybrid, SheepHybridMacTransport());
        s_hybrid_online = 0;
    }
    {
        uint32_t i;
        for (i = 0; i < SP_DOCWIN_MAX_DOCS; ++i) {
            SpDocWindow *d = sp_shell_doc_slot_mac(i);
            if (d) {
                SheepHybridCanvasDispose(&d->surface_canvas);
                d->surface_gen = 0u;
                d->surface_w = 0;
                d->surface_h = 0;
                d->surface_dirty = 0;
                d->surface_fail_w = 0;
                d->surface_fail_h = 0;
                d->use_surface = 0;
            }
        }
    }
    SheepHybridMacDispose();
}

int LabMayClose(int interactive)
{
    return may_close(NULL, interactive);
}

void LabDocumentActivate(int active)
{
    (void)active;
}

void LabDocumentDispose(void)
{
    on_dispose(NULL);
}

static void on_scroll_changed(void *user, SpDocWindow *dw)
{
    (void)user;
    if (dw && dw->is_engine_doc) {
        if (use_shm_surface()) {
            dw->surface_dirty = 1;
            return;
        }
        dw->gw_has_pixels = 0;
        sp_docwin_clear_checkerboard_mac(dw);
        bump_and_clear_inflight(dw, &s_state);
        queue_all_visible(dw);
    }
}

int main(void)
{
    SpShellConfig cfg;
    uint32_t i;
    for (i = 0; i < SP_DOCWIN_MAX_DOCS; ++i) {
        sp_state_init(&s_doc_states[i]);
    }
    s_cur_state = &s_doc_states[0];
    sp_state_load_demo_doc(&s_state, "SheepPhotoSample.pcraft", 512, 512);
    sp_schema_init(&s_schema);
    (void)sp_menus_build_model(&s_menu_model, &s_schema, &s_state);
    sp_state_compute_layout(640, 480, &s_layout);

    shui_gesture_init(&s_gesture, SHUI_GESTURE_POINT);
    s_gesture.brush_size = (double)s_state.brush_size;
    sp_m10_path_init(&s_path);
    shui_bezier_init(&s_bezier);
    sp_m10_actions_init(&s_actions);
    shui_action_list_init(&s_action_ui);
    sp_layers_ui_set_path_info_mac(0, 0);
    sp_layers_ui_set_action_state_mac(&s_action_ui);
    sp_tools_ui_set_update_cb_mac(dlg_on_update_cb, NULL);
    memset(&cfg, 0, sizeof(cfg));
    cfg.state = &s_state;
    cfg.menu_model = &s_menu_model;
    cfg.schema = &s_schema;
    cfg.engine_ready = is_engine_ready;
    cfg.phase_label = get_phase_label;
    cfg.on_idle = step_engine_idle;
    cfg.on_command = on_command;
    cfg.on_canvas_click = on_canvas_click;
    cfg.on_guide_add = on_guide_add_cb;
    cfg.on_space_spring = on_space_spring_cb;
    cfg.on_open_doc = on_open_doc_ae;
    cfg.on_zoom_set = on_zoom_set_cb;
    cfg.on_pan_set = on_pan_set_cb;
    cfg.on_color_changed = on_color_changed_cb;
    cfg.on_key = on_key;
    cfg.on_scroll_changed = on_scroll_changed;
    cfg.on_may_close = may_close;
    cfg.on_may_close_doc = may_close_doc;
    cfg.on_doc_activated = on_doc_activated;
    cfg.on_doc_state = on_doc_state;
    cfg.on_dispose = on_dispose;
    cfg.layers_cb.on_cmd = on_command;
    cfg.layers_cb.on_opacity = on_layer_opacity_cb;
    cfg.layers_cb.on_blend = on_layer_blend_cb;
    cfg.layers_cb.on_eye = on_layer_eye_cb;
    cfg.layers_cb.on_history_jump = on_history_jump_cb;
    cfg.layers_cb.on_reorder = on_layer_reorder_cb;
    cfg.layers_cb.on_rename = on_layer_rename_cb;
    cfg.layers_cb.on_channel = on_channel_solo_cb;

    if (!sp_shell_init_mac(&cfg, &s_layout, "SheepPhotoSample.pcraft")) {
        return 1;
    }
    sp_state_compute_layout(qd.screenBits.bounds.right, qd.screenBits.bounds.bottom, &s_layout);
    sp_shell_reset_layout_mac(&s_layout);
    rebuild_menus_from_schema();
    sp_shell_run_mac();
    return 0;
}
