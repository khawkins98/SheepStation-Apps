#include "sp_state.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int clamp_int(int v, int lo, int hi)
{
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static void save_snapshot(const SpAppState *st, SpLayerSnapshot *snap)
{
    memcpy(snap->layers, st->layers, sizeof(st->layers));
    snap->layer_count = st->layer_count;
    snap->selected_layer = st->selected_layer;
}

static void load_snapshot(SpAppState *st, const SpLayerSnapshot *snap)
{
    memcpy(st->layers, snap->layers, sizeof(st->layers));
    st->layer_count = snap->layer_count;
    st->selected_layer = snap->selected_layer;
}

static void push_undo(SpAppState *st)
{
    if (st->undo_depth >= SP_MAX_UNDO_DEPTH) {
        memmove(&st->undo_stack[0], &st->undo_stack[1],
                (SP_MAX_UNDO_DEPTH - 1u) * sizeof(SpLayerSnapshot));
        st->undo_depth = SP_MAX_UNDO_DEPTH - 1u;
    }
    save_snapshot(st, &st->undo_stack[st->undo_depth++]);
    st->redo_depth = 0;
}

static int is_generic_ready_status(const char *msg)
{
    if (!msg || !msg[0]) return 1;
    if (strcmp(msg, "Ready") == 0) return 1;
    if (strncmp(msg, "Ready.", 6) == 0) return 1;
    return 0;
}

void sp_state_set_status(SpAppState *st, const char *msg)
{
    if (!st) {
        return;
    }
    /* Guard active sticky notices (e.g. non-raster Paint Bucket refusal)
     * against being clobbered by a generic idle "Ready" update. Explicit
     * tool/edit/error messages still replace immediately. */
    if (st->status_sticky_ticks > 0u && is_generic_ready_status(msg)) {
        return;
    }
    st->status_sticky_ticks = 0u;
    snprintf(st->status, sizeof(st->status), "%s", msg ? msg : "");
}

void sp_state_set_status_notice(SpAppState *st, const char *msg, uint32_t sticky_ticks)
{
    if (!st) {
        return;
    }
    snprintf(st->status, sizeof(st->status), "%s", msg ? msg : "");
    st->status_sticky_ticks = sticky_ticks;
}

void sp_state_set_idle_status(SpAppState *st, const char *msg)
{
    if (!st || st->status_sticky_ticks > 0u) {
        return;
    }
    snprintf(st->status, sizeof(st->status), "%s", msg ? msg : "");
}

void sp_state_tick_status(SpAppState *st, uint32_t elapsed_ticks)
{
    if (!st || st->status_sticky_ticks == 0u) {
        return;
    }
    if (elapsed_ticks >= st->status_sticky_ticks) {
        st->status_sticky_ticks = 0u;
    } else {
        st->status_sticky_ticks -= elapsed_ticks;
    }
}

void sp_state_set_doc_dims(SpAppState *st, uint32_t new_w, uint32_t new_h)
{
    if (!st || new_w == 0u || new_h == 0u) {
        return;
    }
    st->doc_w = new_w;
    st->doc_h = new_h;
    st->viewport_gen++;
    st->info_gen++;
    st->info_dirty = 1;
    st->thumbs.minimap_dirty = 1u;
}

int sp_state_apply_doc_resize(SpAppState *st, uint32_t new_w, uint32_t new_h)
{
    char msg[SP_STATUS_MAX];
    if (!st || !st->doc_loaded || new_w == 0u || new_h == 0u) {
        return 0;
    }
    sp_state_set_doc_dims(st, new_w, new_h);
    st->doc_rev++;
    st->dirty = 1;
    snprintf(msg, sizeof(msg), "Image resized to %ux%u.",
             (unsigned)new_w, (unsigned)new_h);
    sp_state_set_status(st, msg);
    return 1;
}

int sp_state_apply_canvas_size(SpAppState *st, uint32_t new_w, uint32_t new_h)
{
    char msg[SP_STATUS_MAX];
    if (!st || !st->doc_loaded || new_w == 0u || new_h == 0u) {
        return 0;
    }
    sp_state_set_doc_dims(st, new_w, new_h);
    st->doc_rev++;
    st->dirty = 1;
    snprintf(msg, sizeof(msg), "Canvas size set to %ux%u.",
             (unsigned)new_w, (unsigned)new_h);
    sp_state_set_status(st, msg);
    return 1;
}

int sp_state_apply_crop(SpAppState *st, uint32_t new_w, uint32_t new_h)
{
    char msg[SP_STATUS_MAX];
    if (!st || !st->doc_loaded || new_w == 0u || new_h == 0u) {
        return 0;
    }
    sp_state_set_doc_dims(st, new_w, new_h);
    st->crop_live_active = 0;
    st->doc_rev++;
    st->dirty = 1;
    snprintf(msg, sizeof(msg), "Cropped to %ux%u.",
             (unsigned)new_w, (unsigned)new_h);
    sp_state_set_status(st, msg);
    return 1;
}

void sp_state_clear_info_dirty(SpAppState *st)
{
    if (!st) {
        return;
    }
    st->info_dirty = 0;
}

void sp_state_init(SpAppState *st)
{
    if (!st) {
        return;
    }
    memset(st, 0, sizeof(*st));
    st->active_tool = SP_TOOL_BRUSH;
    st->brush_size = SP_BRUSH_DEFAULT;
    st->brush_hardness = 80;
    st->brush_opacity = 100;
    st->brush_flow = 100;
    st->wand_tolerance = 32;
    st->wand_contiguous = 1;
    st->marquee_feather = 0;
    st->marquee_anti_alias = 1;
    st->gradient_shape = 0;
    st->gradient_reverse = 0;
    st->gradient_opacity = 100;
    st->type_size = 24;
    st->type_weight = 400;
    st->type_align = 0;
    snprintf(st->color_mode, sizeof(st->color_mode), "RGBA/8");
    st->rulers_visible = 1;
    st->brush_rgba[0] = 24;
    st->brush_rgba[1] = 88;
    st->brush_rgba[2] = 180;
    st->brush_rgba[3] = 255;
    st->fg_rgba[0] = 24;
    st->fg_rgba[1] = 88;
    st->fg_rgba[2] = 180;
    st->fg_rgba[3] = 255;
    st->bg_rgba[0] = 255;
    st->bg_rgba[1] = 255;
    st->bg_rgba[2] = 255;
    st->bg_rgba[3] = 255;
    st->zoom_pct = 100;
    st->viewport_gen = 1;
    st->view_scale_num = 1;
    st->view_scale_den = 1;
    st->preview_enabled = 1;
    st->layers_palette_open = 1;
    st->tools_palette_open = 1;
    st->options_palette_open = 1;
    st->history_palette_open = 0;
    st->color_palette_open = 0;
    st->info_palette_open = 0;
    st->info_gen = 1u;
    st->info_dirty = 0;
    st->dock_group_open[SP_DOCK_LAYERS] = 1u;
    st->doc_tabs_visible = 1;
    st->task_bar_visible = 1;
    st->guides_visible = 1;
    st->grid_visible = 0;
    st->snap_enabled = 1;
    st->rename_active = 0;
    st->rename_layer_idx = -1;
    st->drag_src_layer = -1;
    st->drag_target_idx = -1;
    sp_state_reset_transform(st);
    st->clone_src_set = 0;
    st->clone_src_x = 0;
    st->clone_src_y = 0;
    st->clone_aligned = 1;
    st->retouch_strength = 50;
    st->retouch_range = 1;
    st->sponge_mode = 0;
    st->grid_step = 32;
    st->grid_subdiv = 4;
    st->poly_pt_count = 0u;
    sp_thumb_cache_init(&st->thumbs, 0u);
    sp_state_set_status(st, "Ready. Open a .pcraft project or try the preview canvas.");
}

void sp_state_load_demo_doc(SpAppState *st, const char *name,
                            uint32_t w, uint32_t h)
{
    SpRect full;
    if (!st) {
        return;
    }
    sp_state_init(st);
    st->doc_loaded = 1;
    snprintf(st->doc_name, sizeof(st->doc_name), "%s",
             (name && name[0]) ? name : "SheepPhotoStage0Ref.pcraft");
    st->doc_w = (w > 0) ? w : 512u;
    st->doc_h = (h > 0) ? h : 512u;
    st->doc_rev = 1u;
    st->dirty = 0;

    /* Matches engine.rs bottom-to-top layer order: [0]=bottom, [layer_count-1]=top. */
    st->layer_count = 3u;
    st->layers[0].id = 1u;
    snprintf(st->layers[0].name, SP_LAYER_NAME_MAX, "BackgroundGradient");
    snprintf(st->layers[0].blend_mode, SP_BLEND_NAME_MAX, "Normal");
    st->layers[0].opacity_pct = 100u;
    st->layers[0].fill_opacity_pct = 100u;
    st->layers[0].visible = 1u;

    st->layers[1].id = 3u;
    snprintf(st->layers[1].name, SP_LAYER_NAME_MAX, "ForegroundGroup");
    snprintf(st->layers[1].blend_mode, SP_BLEND_NAME_MAX, "PassThrough");
    st->layers[1].opacity_pct = 100u;
    st->layers[1].fill_opacity_pct = 100u;
    st->layers[1].visible = 1u;
    st->layers[1].is_group = 1u;

    st->layers[2].id = 2u;
    snprintf(st->layers[2].name, SP_LAYER_NAME_MAX, "TopPattern");
    snprintf(st->layers[2].blend_mode, SP_BLEND_NAME_MAX, "Normal");
    st->layers[2].opacity_pct = 100u;
    st->layers[2].fill_opacity_pct = 100u;
    st->layers[2].visible = 1u;
    st->layers[2].has_mask = 1u;
    st->layers[2].mask_enabled = 1u;

    st->history_len = 1u;
    st->history_index = 0u;
    st->history[0].index = 0u;
    snprintf(st->history[0].label, SP_HISTORY_LABEL_MAX, "Open Sample");
    st->history[0].active = 1u;

    st->selected_layer = 2u;
    full.x0 = 0;
    full.y0 = 0;
    full.x1 = (st->doc_w < (uint32_t)SP_INK_MAX_W) ? (int)st->doc_w : SP_INK_MAX_W;
    full.y1 = (st->doc_h < (uint32_t)SP_INK_MAX_H) ? (int)st->doc_h : SP_INK_MAX_H;
    sp_ink_reset(&st->ink, full.x1, full.y1, full, st->doc_rev);
    sp_state_set_status(st, "Loaded layered preview. Edits stay safe until discarded.");
}

void sp_state_modal_enter(SpAppState *st)
{
    if (!st) {
        return;
    }
    if (st->modal_depth < 1024) {
        st->modal_depth++;
    }
    st->in_modal = (st->modal_depth > 0) ? 1 : 0;
}

void sp_state_modal_exit(SpAppState *st)
{
    if (!st) {
        return;
    }
    if (st->modal_depth > 0) {
        st->modal_depth--;
    }
    st->in_modal = (st->modal_depth > 0) ? 1 : 0;
}

int sp_state_should_poll_idle(const SpAppState *st)
{
    if (!st || st->closing || st->in_modal || st->modal_depth > 0) {
        return 0;
    }
    return 1;
}

static int apply_edit_commit(SpAppState *st, uint32_t op, const char *msg)
{
    st->doc_rev++;
    st->dirty = 1;
    st->last_engine_op = op;
    sp_state_set_status(st, msg);
    return 1;
}

int sp_state_set_layer_opacity(SpAppState *st, uint32_t layer_index, int pct)
{
    int clamped;
    char msg[SP_STATUS_MAX];
    if (!st || !st->doc_loaded || layer_index >= st->layer_count) {
        return 0;
    }
    clamped = clamp_int(pct, 0, 100);
    if ((int)st->layers[layer_index].opacity_pct == clamped) {
        return 0;
    }
    push_undo(st);
    st->layers[layer_index].opacity_pct = (uint8_t)clamped;
    st->selected_layer = layer_index;
    snprintf(msg, sizeof(msg), "%s opacity set to %d%% (rev %u).",
             st->layers[layer_index].name, clamped, (unsigned)(st->doc_rev + 1u));
    return apply_edit_commit(st, SP_OP_SET_LAYER_OPACITY, msg);
}

int sp_state_set_layer_visible(SpAppState *st, uint32_t layer_index, int visible)
{
    int v = visible ? 1 : 0;
    char msg[SP_STATUS_MAX];
    if (!st || !st->doc_loaded || layer_index >= st->layer_count) {
        return 0;
    }
    if ((int)st->layers[layer_index].visible == v) {
        return 0;
    }
    push_undo(st);
    st->layers[layer_index].visible = (uint8_t)v;
    st->selected_layer = layer_index;
    snprintf(msg, sizeof(msg), "%s %s (rev %u).",
             st->layers[layer_index].name, v ? "shown" : "hidden",
             (unsigned)(st->doc_rev + 1u));
    return apply_edit_commit(st, SP_OP_SET_LAYER_VISIBLE, msg);
}

int sp_state_set_zoom(SpAppState *st, int zoom_pct)
{
    int clamped = clamp_int(zoom_pct, 25, 800);
    if (!st) {
        return 0;
    }
    if (st->zoom_pct == clamped) {
        return 0;
    }
    st->zoom_pct = clamped;
    st->viewport_gen++;
    {
        char msg[SP_STATUS_MAX];
        snprintf(msg, sizeof(msg), "Zoom %d%% (viewport %u).",
                 clamped, (unsigned)st->viewport_gen);
        sp_state_set_status(st, msg);
    }
    return 1;
}

int sp_state_set_pan(SpAppState *st, int pan_x, int pan_y)
{
    if (!st) {
        return 0;
    }
    if (st->pan_x == pan_x && st->pan_y == pan_y) {
        return 0;
    }
    st->pan_x = pan_x;
    st->pan_y = pan_y;
    st->viewport_gen++;
    return 1;
}

int sp_state_commit_stroke(SpAppState *st)
{
    char msg[SP_STATUS_MAX];
    if (!st || !st->doc_loaded || st->selected_layer >= st->layer_count) {
        return 0;
    }
    if (st->active_tool != SP_TOOL_BRUSH && st->active_tool != SP_TOOL_ERASER) {
        return 0;
    }
    push_undo(st);
    snprintf(msg, sizeof(msg), "%s stroke committed on %s (rev %u).",
             sp_tool_name(st->active_tool),
             st->layers[st->selected_layer].name,
             (unsigned)(st->doc_rev + 1u));
    return apply_edit_commit(st, SP_OP_APPLY_STROKE, msg);
}

void sp_state_note_save_copy_done(SpAppState *st, uint32_t saved_rev)
{
    char msg[SP_STATUS_MAX];
    if (!st) {
        return;
    }
    /* Save Copy NEVER clears dirty and NEVER rewinds doc_rev. */
    st->has_saved_copy = 1;
    st->last_saved_copy_rev = saved_rev;
    if (saved_rev != st->doc_rev) {
        snprintf(msg, sizeof(msg),
                 "Copy saved for rev %u; newer edits (rev %u) remain unsaved.",
                 (unsigned)saved_rev, (unsigned)st->doc_rev);
    } else if (st->dirty) {
        snprintf(msg, sizeof(msg),
                 "Copy saved (rev %u). Source document stays dirty.",
                 (unsigned)saved_rev);
    } else {
        snprintf(msg, sizeof(msg), "Copy saved (rev %u).", (unsigned)saved_rev);
    }
    sp_state_set_status(st, msg);
}

void sp_state_begin_pending(SpAppState *st, SpPendingOp op,
                            uint32_t req_id, uint32_t doc_rev,
                            uint64_t total_bytes)
{
    if (!st) {
        return;
    }
    st->pending_op = op;
    st->pending_req_id = req_id;
    st->pending_rev = doc_rev;
    st->pending_done = 0;
    st->pending_total = total_bytes;
    st->cancel_requested = 0;
}

void sp_state_update_progress(SpAppState *st, uint64_t done_bytes,
                              uint64_t total_bytes)
{
    if (!st || st->pending_op == SP_PEND_NONE) {
        return;
    }
    st->pending_done = done_bytes;
    if (total_bytes > 0) {
        st->pending_total = total_bytes;
    }
}

uint32_t sp_state_request_cancel(SpAppState *st)
{
    if (!st || st->pending_op == SP_PEND_NONE) {
        return 0;
    }
    st->cancel_requested = 1;
    sp_state_set_status(st, "Canceling pending operation...");
    return st->pending_req_id;
}

int sp_state_finish_pending(SpAppState *st, uint32_t req_id,
                            uint32_t reply_rev, int ok)
{
    if (!st || st->pending_op == SP_PEND_NONE) {
        return 0;
    }
    if (st->pending_req_id != req_id) {
        return 0;
    }
    /* Never allow a stale reply from rev R to clobber a newer doc_rev R+1. */
    if ((st->pending_op == SP_PEND_SUBMIT || st->pending_op == SP_PEND_TILE_RENDER) &&
        reply_rev < st->doc_rev) {
        st->pending_op = SP_PEND_NONE;
        st->pending_req_id = 0;
        st->cancel_requested = 0;
        sp_state_set_status(st, "Ignored stale engine reply from earlier revision.");
        return 0;
    }
    st->pending_op = SP_PEND_NONE;
    st->pending_req_id = 0;
    if (st->cancel_requested) {
        st->cancel_requested = 0;
        sp_state_set_status(st, "Operation canceled. Document edits preserved.");
        return 1;
    }
    st->cancel_requested = 0;
    if (!ok) {
        sp_state_set_status(st, "Engine operation failed. Document edits preserved.");
    }
    return 1;
}

/*
 * Command availability is derived purely from document/modal/busy state.
 * Closing either or both floating palettes never disables a command.
 */
int sp_state_command_enabled(const SpAppState *st, int cmd_id)
{
    if (!st || st->in_modal || st->modal_depth > 0 || cmd_id == SP_CMD_DIVIDER) {
        return 0;
    }
    if (cmd_id == SP_CMD_CANCEL) {
        return (st->pending_op != SP_PEND_NONE) ? 1 : 0;
    }
    /* Strictly gate all other commands (mutating, open, save, recover, reconnect)
       while an engine operation or stream is in flight so local state never drifts. */
    if (st->pending_op != SP_PEND_NONE) {
        return 0;
    }
    if (cmd_id == SP_CMD_OPEN || cmd_id == SP_CMD_NEW_SAMPLE ||
        cmd_id == SP_CMD_RECOVER || cmd_id == SP_CMD_RECONNECT) {
        return 1;
    }
    if (!st->doc_loaded) {
        return 0;
    }
    if (cmd_id == SP_CMD_SAVE_COPY) {
        return 1;
    }
    if (cmd_id == SP_CMD_VIEW_RULERS ||
        (cmd_id >= SP_CMD_VIEW_GUIDES && cmd_id <= SP_CMD_VIEW_DOC_TABS)) return 1;
    if (cmd_id == SP_CMD_VIEW_GUIDE_NEW) return 1;
    if (cmd_id == SP_CMD_VIEW_GUIDE_CLEAR) return st->guide_count > 0u;
    if (cmd_id == SP_CMD_ZOOM_IN)     return st->zoom_pct < 800;
    if (cmd_id == SP_CMD_ZOOM_OUT)    return st->zoom_pct > 25;
    if (cmd_id == SP_CMD_ZOOM_FIT || cmd_id == SP_CMD_ZOOM_ACTUAL) return 1;
    if (cmd_id == SP_CMD_UNDO)        return st->undo_depth > 0;
    if (cmd_id == SP_CMD_REDO)        return st->redo_depth > 0;
    if (cmd_id == SP_CMD_TOOL_MOVE || cmd_id == SP_CMD_TOOL_BRUSH ||
        cmd_id == SP_CMD_TOOL_ERASER ||
        (cmd_id >= SP_CMD_TOOL_MARQUEE_RECT && cmd_id <= SP_CMD_TOOL_ZOOM) ||
        (cmd_id >= SP_CMD_TOOL_PENCIL && cmd_id <= SP_CMD_TOOL_SHAPE_LINE) ||
        cmd_id == SP_CMD_SWAP_COLORS || cmd_id == SP_CMD_RESET_COLORS) return 1;
    if (cmd_id >= SP_CMD_TYPE_SIZE_INC && cmd_id <= SP_CMD_TYPE_ALIGN_RIGHT) return 1;
    if (cmd_id == SP_CMD_BRUSH_SMALLER) return st->brush_size > SP_BRUSH_MIN;
    if (cmd_id == SP_CMD_BRUSH_LARGER)  return st->brush_size < SP_BRUSH_MAX;
    if (cmd_id == SP_CMD_LAYER_TOGGLE_VIS) return st->layer_count > 0;
    if (cmd_id == SP_CMD_LAYER_NEXT || cmd_id == SP_CMD_LAYER_PREV) {
        return st->layer_count > 1;
    }
    if (cmd_id == SP_CMD_OPACITY_DEC10 || cmd_id == SP_CMD_OPACITY_DEC1) {
        return st->layer_count > 0 && st->selected_layer < st->layer_count &&
               st->layers[st->selected_layer].opacity_pct > 0;
    }
    if (cmd_id == SP_CMD_OPACITY_INC10 || cmd_id == SP_CMD_OPACITY_INC1) {
        return st->layer_count > 0 && st->selected_layer < st->layer_count &&
               st->layers[st->selected_layer].opacity_pct < 100;
    }
    if (cmd_id == SP_CMD_OPACITY_73 || cmd_id == SP_CMD_OPACITY_100 ||
        cmd_id == SP_CMD_OPACITY_10 || cmd_id == SP_CMD_OPACITY_25 ||
        cmd_id == SP_CMD_OPACITY_50 || cmd_id == SP_CMD_OPACITY_75 ||
        (cmd_id >= SP_CMD_OPACITY_20 && cmd_id <= SP_CMD_OPACITY_90)) {
        return st->layer_count > 0;
    }
    if (cmd_id >= SP_CMD_SELECT_LAYER_1 && cmd_id <= SP_CMD_SELECT_LAYER_9) {
        uint32_t idx = (uint32_t)(cmd_id - SP_CMD_SELECT_LAYER_1);
        return idx < st->layer_count;
    }
    if (cmd_id >= SP_CMD_SELECT_LAYER_BASE &&
        cmd_id < (int)(SP_CMD_SELECT_LAYER_BASE + SP_MAX_LAYERS)) {
        uint32_t idx = (uint32_t)(cmd_id - SP_CMD_SELECT_LAYER_BASE);
        return idx < st->layer_count;
    }
    if (cmd_id >= SP_CMD_ZOOM_PRESET_BASE && cmd_id < SP_CMD_ZOOM_PRESET_BASE + 10) {
        return 1;
    }
    if (cmd_id >= SP_CMD_BLEND_MODE_BASE && cmd_id < SP_CMD_BLEND_MODE_BASE + 34) {
        return st->layer_count > 0;
    }
    if (cmd_id >= SP_CMD_WIN_TOOLS && cmd_id <= SP_CMD_WIN_RESET_LAYOUT) {
        return 1;
    }
    if (cmd_id >= SP_CMD_WIN_DOCK_COLOR && cmd_id <= SP_CMD_WIN_TASK_BAR) {
        return 1;
    }
    if (cmd_id == SP_CMD_HELP_SHORTCUTS || cmd_id == SP_CMD_HELP_CAPABILITIES) {
        return 1;
    }
    return 0;
}

int sp_state_dispatch(SpAppState *st, int cmd_id)
{
    if (!sp_state_command_enabled(st, cmd_id)) {
        return 0;
    }
    switch (cmd_id) {
    case SP_CMD_CANCEL:
        (void)sp_state_request_cancel(st);
        return 1;
    case SP_CMD_ZOOM_IN: {
        static const int kZooms[10] = {25, 33, 50, 67, 100, 150, 200, 300, 400, 800};
        int i;
        for (i = 0; i < 10; ++i) {
            if (kZooms[i] > st->zoom_pct) return sp_state_set_zoom(st, kZooms[i]);
        }
        return 0;
    }
    case SP_CMD_ZOOM_OUT: {
        static const int kZooms[10] = {25, 33, 50, 67, 100, 150, 200, 300, 400, 800};
        int i;
        for (i = 9; i >= 0; --i) {
            if (kZooms[i] < st->zoom_pct) return sp_state_set_zoom(st, kZooms[i]);
        }
        return 0;
    }
    case SP_CMD_ZOOM_ACTUAL:
        st->pan_x = 0;
        st->pan_y = 0;
        st->viewport_gen++;
        st->zoom_pct = 100;
        sp_state_set_status(st, "Actual pixels (100%).");
        return 1;
    case SP_CMD_ZOOM_FIT:
        st->pan_x = 0;
        st->pan_y = 0;
        st->viewport_gen++;
        st->zoom_pct = 50;
        sp_state_set_status(st, "Fit to window (50%).");
        return 1;
    case SP_CMD_UNDO:
        if (st->undo_depth == 0) return 0;
        if (st->redo_depth < SP_MAX_UNDO_DEPTH) {
            save_snapshot(st, &st->redo_stack[st->redo_depth++]);
        }
        load_snapshot(st, &st->undo_stack[--st->undo_depth]);
        return apply_edit_commit(st, SP_OP_UNDO, "Undid last edit.");
    case SP_CMD_REDO:
        if (st->redo_depth == 0) return 0;
        if (st->undo_depth < SP_MAX_UNDO_DEPTH) {
            save_snapshot(st, &st->undo_stack[st->undo_depth++]);
        }
        load_snapshot(st, &st->redo_stack[--st->redo_depth]);
        return apply_edit_commit(st, SP_OP_REDO, "Redid edit.");
    case SP_CMD_TOOL_MOVE:
        st->active_tool = SP_TOOL_MOVE;
        sp_state_set_status(st, "Tool: Move.");
        return 1;
    case SP_CMD_TOOL_BRUSH:
        st->active_tool = SP_TOOL_BRUSH;
        sp_state_set_status(st, "Tool: Brush.");
        return 1;
    case SP_CMD_TOOL_ERASER:
        st->active_tool = SP_TOOL_ERASER;
        sp_state_set_status(st, "Tool: Eraser.");
        return 1;
    case SP_CMD_TOOL_MARQUEE_RECT: st->active_tool = SP_TOOL_MARQUEE_RECT; sp_state_set_status(st, "Tool: Rect Marquee."); return 1;
    case SP_CMD_TOOL_MARQUEE_ELL:  st->active_tool = SP_TOOL_MARQUEE_ELLIPSE; sp_state_set_status(st, "Tool: Ellipse Marquee."); return 1;
    case SP_CMD_TOOL_LASSO:        st->active_tool = SP_TOOL_LASSO; sp_state_set_status(st, "Tool: Lasso."); return 1;
    case SP_CMD_TOOL_MAGIC_WAND:   st->active_tool = SP_TOOL_MAGIC_WAND; sp_state_set_status(st, "Tool: Magic Wand."); return 1;
    case SP_CMD_TOOL_CROP:         st->active_tool = SP_TOOL_CROP; sp_state_set_status(st, "Tool: Crop."); return 1;
    case SP_CMD_TOOL_BUCKET:       st->active_tool = SP_TOOL_BUCKET; sp_state_set_status(st, "Tool: Paint Bucket."); return 1;
    case SP_CMD_TOOL_GRADIENT:     st->active_tool = SP_TOOL_GRADIENT; sp_state_set_status(st, "Tool: Gradient."); return 1;
    case SP_CMD_TOOL_EYEDROPPER:   st->active_tool = SP_TOOL_EYEDROPPER; sp_state_set_status(st, "Tool: Eyedropper."); return 1;
    case SP_CMD_TOOL_TYPE:         st->active_tool = SP_TOOL_TYPE; sp_state_set_status(st, "Tool: Type (read-only in M2)."); return 1;
    case SP_CMD_TOOL_HAND:         st->active_tool = SP_TOOL_HAND; sp_state_set_status(st, "Tool: Hand."); return 1;
    case SP_CMD_TOOL_ZOOM:         st->active_tool = SP_TOOL_ZOOM; sp_state_set_status(st, "Tool: Zoom."); return 1;
    case SP_CMD_SWAP_COLORS: {
        uint8_t tmp[4];
        memcpy(tmp, st->fg_rgba, 4);
        memcpy(st->fg_rgba, st->bg_rgba, 4);
        memcpy(st->bg_rgba, tmp, 4);
        memcpy(st->brush_rgba, st->fg_rgba, 4);
        sp_state_set_status(st, "Swapped foreground and background colors.");
        return 1;
    }
    case SP_CMD_RESET_COLORS:
        st->fg_rgba[0] = 0; st->fg_rgba[1] = 0; st->fg_rgba[2] = 0; st->fg_rgba[3] = 255;
        st->bg_rgba[0] = 255; st->bg_rgba[1] = 255; st->bg_rgba[2] = 255; st->bg_rgba[3] = 255;
        memcpy(st->brush_rgba, st->fg_rgba, 4);
        sp_state_set_status(st, "Reset colors to Black/White.");
        return 1;
    case SP_CMD_BRUSH_SMALLER:
        st->brush_size = clamp_int(st->brush_size - ((st->brush_size > 8) ? 4 : 1),
                                   SP_BRUSH_MIN, SP_BRUSH_MAX);
        {
            char msg[SP_STATUS_MAX];
            snprintf(msg, sizeof(msg), "Brush size %d px.", st->brush_size);
            sp_state_set_status(st, msg);
        }
        return 1;
    case SP_CMD_BRUSH_LARGER:
        st->brush_size = clamp_int(st->brush_size + ((st->brush_size >= 8) ? 4 : 1),
                                   SP_BRUSH_MIN, SP_BRUSH_MAX);
        {
            char msg[SP_STATUS_MAX];
            snprintf(msg, sizeof(msg), "Brush size %d px.", st->brush_size);
            sp_state_set_status(st, msg);
        }
        return 1;
    case SP_CMD_LAYER_TOGGLE_VIS:
        if (st->selected_layer >= st->layer_count) return 0;
        return sp_state_set_layer_visible(st, st->selected_layer,
                                          !st->layers[st->selected_layer].visible);
    case SP_CMD_LAYER_NEXT:
        st->selected_layer = (st->selected_layer + 1u) % st->layer_count;
        {
            char msg[SP_STATUS_MAX];
            snprintf(msg, sizeof(msg), "Selected layer %u: %s.",
                     (unsigned)(st->selected_layer + 1u),
                     st->layers[st->selected_layer].name);
            sp_state_set_status(st, msg);
        }
        return 1;
    case SP_CMD_LAYER_PREV:
        st->selected_layer = (st->selected_layer + st->layer_count - 1u) % st->layer_count;
        {
            char msg[SP_STATUS_MAX];
            snprintf(msg, sizeof(msg), "Selected layer %u: %s.",
                     (unsigned)(st->selected_layer + 1u),
                     st->layers[st->selected_layer].name);
            sp_state_set_status(st, msg);
        }
        return 1;
    case SP_CMD_OPACITY_DEC10:
        if (st->selected_layer >= st->layer_count) return 0;
        return sp_state_set_layer_opacity(st, st->selected_layer,
                                          (int)st->layers[st->selected_layer].opacity_pct - 10);
    case SP_CMD_OPACITY_INC10:
        if (st->selected_layer >= st->layer_count) return 0;
        return sp_state_set_layer_opacity(st, st->selected_layer,
                                          (int)st->layers[st->selected_layer].opacity_pct + 10);
    case SP_CMD_OPACITY_DEC1:
        if (st->selected_layer >= st->layer_count) return 0;
        return sp_state_set_layer_opacity(st, st->selected_layer,
                                          (int)st->layers[st->selected_layer].opacity_pct - 1);
    case SP_CMD_OPACITY_INC1:
        if (st->selected_layer >= st->layer_count) return 0;
        return sp_state_set_layer_opacity(st, st->selected_layer,
                                          (int)st->layers[st->selected_layer].opacity_pct + 1);
    case SP_CMD_VIEW_RULERS:
        st->rulers_visible = !st->rulers_visible;
        sp_state_set_status(st, st->rulers_visible ? "Rulers shown." : "Rulers hidden.");
        return 1;
    case SP_CMD_VIEW_GUIDES:
        st->guides_visible = !st->guides_visible;
        sp_state_set_status(st, st->guides_visible ? "Guides shown." : "Guides hidden.");
        return 1;
    case SP_CMD_VIEW_GUIDE_NEW:
        if (st->guide_count < 64u) st->guide_count++;
        st->guides_visible = 1;
        sp_state_set_status(st, "Added guide.");
        return 1;
    case SP_CMD_VIEW_GUIDE_CLEAR:
        st->guide_count = 0u;
        sp_state_set_status(st, "Cleared guides.");
        return 1;
    case SP_CMD_VIEW_GRID:
        st->grid_visible = !st->grid_visible;
        sp_state_set_status(st, st->grid_visible ? "Grid shown." : "Grid hidden.");
        return 1;
    case SP_CMD_VIEW_SNAP:
        st->snap_enabled = !st->snap_enabled;
        sp_state_set_status(st, st->snap_enabled ? "Snap enabled." : "Snap disabled.");
        return 1;
    case SP_CMD_VIEW_DOC_TABS:
        st->doc_tabs_visible = !st->doc_tabs_visible;
        sp_state_set_status(st, st->doc_tabs_visible ? "Document tabs shown." : "Document tabs hidden.");
        return 1;
    case SP_CMD_VIEW_TASK_BAR:
    case SP_CMD_WIN_TASK_BAR:
        st->task_bar_visible = !st->task_bar_visible;
        sp_state_set_status(st, st->task_bar_visible ? "Contextual Task Bar shown." : "Contextual Task Bar hidden.");
        return 1;
    case SP_CMD_WIN_DOCK_COLOR:
        return sp_state_toggle_dock_group(st, SP_DOCK_COLOR);
    case SP_CMD_WIN_DOCK_PROPS:
        return sp_state_toggle_dock_group(st, SP_DOCK_PROPS);
    case SP_CMD_WIN_DOCK_LAYERS:
        return sp_state_toggle_dock_group(st, SP_DOCK_LAYERS);
    case SP_CMD_WIN_DOCK_HISTORY:
        return sp_state_toggle_dock_group(st, SP_DOCK_HISTORY);
    case SP_CMD_WIN_DOCK_NAV:
        return sp_state_toggle_dock_group(st, SP_DOCK_NAV);
    case SP_CMD_TYPE_SIZE_INC:
        st->type_size = clamp_int(st->type_size + ((st->type_size >= 24) ? 6 : 2), 8, 200);
        sp_state_set_status(st, "Increased type size.");
        return 1;
    case SP_CMD_TYPE_SIZE_DEC:
        st->type_size = clamp_int(st->type_size - ((st->type_size > 24) ? 6 : 2), 8, 200);
        sp_state_set_status(st, "Decreased type size.");
        return 1;
    case SP_CMD_TYPE_SIZE_12: st->type_size = 12; return 1;
    case SP_CMD_TYPE_SIZE_18: st->type_size = 18; return 1;
    case SP_CMD_TYPE_SIZE_24: st->type_size = 24; return 1;
    case SP_CMD_TYPE_SIZE_36: st->type_size = 36; return 1;
    case SP_CMD_TYPE_SIZE_48: st->type_size = 48; return 1;
    case SP_CMD_TYPE_SIZE_72: st->type_size = 72; return 1;
    case SP_CMD_TYPE_WEIGHT_400: st->type_weight = 400; return 1;
    case SP_CMD_TYPE_WEIGHT_500: st->type_weight = 500; return 1;
    case SP_CMD_TYPE_WEIGHT_600: st->type_weight = 600; return 1;
    case SP_CMD_TYPE_WEIGHT_700: st->type_weight = 700; return 1;
    case SP_CMD_TYPE_ALIGN_LEFT: st->type_align = 0; return 1;
    case SP_CMD_TYPE_ALIGN_CENTER: st->type_align = 1; return 1;
    case SP_CMD_TYPE_ALIGN_RIGHT: st->type_align = 2; return 1;
    case SP_CMD_TOOL_PENCIL:        st->active_tool = SP_TOOL_PENCIL; sp_state_set_status(st, "Tool: Pencil."); return 1;
    case SP_CMD_TOOL_CLONE_STAMP:   st->active_tool = SP_TOOL_CLONE_STAMP; sp_state_set_status(st, "Tool: Clone Stamp."); return 1;
    case SP_CMD_TOOL_SPOT_HEALING:  st->active_tool = SP_TOOL_SPOT_HEALING; sp_state_set_status(st, "Tool: Spot Healing."); return 1;
    case SP_CMD_TOOL_HEALING:       st->active_tool = SP_TOOL_HEALING; sp_state_set_status(st, "Tool: Healing."); return 1;
    case SP_CMD_TOOL_DODGE:         st->active_tool = SP_TOOL_DODGE; sp_state_set_status(st, "Tool: Dodge."); return 1;
    case SP_CMD_TOOL_BURN:          st->active_tool = SP_TOOL_BURN; sp_state_set_status(st, "Tool: Burn."); return 1;
    case SP_CMD_TOOL_SPONGE:        st->active_tool = SP_TOOL_SPONGE; sp_state_set_status(st, "Tool: Sponge."); return 1;
    case SP_CMD_TOOL_BLUR_BRUSH:    st->active_tool = SP_TOOL_BLUR_BRUSH; sp_state_set_status(st, "Tool: Blur Brush."); return 1;
    case SP_CMD_TOOL_SHARPEN_BRUSH: st->active_tool = SP_TOOL_SHARPEN_BRUSH; sp_state_set_status(st, "Tool: Sharpen Brush."); return 1;
    case SP_CMD_TOOL_SMUDGE:        st->active_tool = SP_TOOL_SMUDGE; sp_state_set_status(st, "Tool: Smudge."); return 1;
    case SP_CMD_TOOL_BG_ERASER:     st->active_tool = SP_TOOL_BG_ERASER; sp_state_set_status(st, "Tool: Background Eraser."); return 1;
    case SP_CMD_TOOL_MAGIC_ERASER:  st->active_tool = SP_TOOL_MAGIC_ERASER; sp_state_set_status(st, "Tool: Magic Eraser."); return 1;
    case SP_CMD_TOOL_COLOR_REPLACE: st->active_tool = SP_TOOL_COLOR_REPLACE; sp_state_set_status(st, "Tool: Color Replacement."); return 1;
    case SP_CMD_TOOL_POLYGON_LASSO: st->active_tool = SP_TOOL_POLYGON_LASSO; sp_state_set_status(st, "Tool: Polygon Lasso."); return 1;
    case SP_CMD_TOOL_QUICK_SELECT:  st->active_tool = SP_TOOL_QUICK_SELECT; sp_state_set_status(st, "Tool: Quick Selection."); return 1;
    case SP_CMD_TOOL_PEN:           st->active_tool = SP_TOOL_PEN; sp_state_set_status(st, "Tool: Pen."); return 1;
    case SP_CMD_TOOL_PATH_SELECT:   st->active_tool = SP_TOOL_PATH_SELECT; sp_state_set_status(st, "Tool: Path Selection."); return 1;
    case SP_CMD_TOOL_SHAPE_RECT:    st->active_tool = SP_TOOL_SHAPE_RECT; sp_state_set_status(st, "Tool: Rect Shape."); return 1;
    case SP_CMD_TOOL_SHAPE_ELLIPSE: st->active_tool = SP_TOOL_SHAPE_ELLIPSE; sp_state_set_status(st, "Tool: Ellipse Shape."); return 1;
    case SP_CMD_TOOL_SHAPE_POLYGON: st->active_tool = SP_TOOL_SHAPE_POLYGON; sp_state_set_status(st, "Tool: Polygon Shape."); return 1;
    case SP_CMD_TOOL_SHAPE_LINE:    st->active_tool = SP_TOOL_SHAPE_LINE; sp_state_set_status(st, "Tool: Line Shape."); return 1;
    case SP_CMD_OPACITY_10:
        return sp_state_set_layer_opacity(st, st->selected_layer, 10);
    case SP_CMD_OPACITY_20:
        return sp_state_set_layer_opacity(st, st->selected_layer, 20);
    case SP_CMD_OPACITY_25:
        return sp_state_set_layer_opacity(st, st->selected_layer, 25);
    case SP_CMD_OPACITY_30:
        return sp_state_set_layer_opacity(st, st->selected_layer, 30);
    case SP_CMD_OPACITY_40:
        return sp_state_set_layer_opacity(st, st->selected_layer, 40);
    case SP_CMD_OPACITY_50:
        return sp_state_set_layer_opacity(st, st->selected_layer, 50);
    case SP_CMD_OPACITY_60:
        return sp_state_set_layer_opacity(st, st->selected_layer, 60);
    case SP_CMD_OPACITY_70:
        return sp_state_set_layer_opacity(st, st->selected_layer, 70);
    case SP_CMD_OPACITY_73:
        return sp_state_set_layer_opacity(st, st->selected_layer, 73);
    case SP_CMD_OPACITY_75:
        return sp_state_set_layer_opacity(st, st->selected_layer, 75);
    case SP_CMD_OPACITY_80:
        return sp_state_set_layer_opacity(st, st->selected_layer, 80);
    case SP_CMD_OPACITY_90:
        return sp_state_set_layer_opacity(st, st->selected_layer, 90);
    case SP_CMD_OPACITY_100:
        return sp_state_set_layer_opacity(st, st->selected_layer, 100);
    default:
        if (cmd_id >= SP_CMD_ZOOM_PRESET_BASE && cmd_id < SP_CMD_ZOOM_PRESET_BASE + 10) {
            static const int kZooms[10] = {25, 33, 50, 67, 100, 150, 200, 300, 400, 800};
            return sp_state_set_zoom(st, kZooms[cmd_id - SP_CMD_ZOOM_PRESET_BASE]);
        }
        if (cmd_id >= SP_CMD_SELECT_LAYER_BASE &&
            cmd_id < (int)(SP_CMD_SELECT_LAYER_BASE + SP_MAX_LAYERS)) {
            uint32_t idx = (uint32_t)(cmd_id - SP_CMD_SELECT_LAYER_BASE);
            if (idx < st->layer_count) {
                char msg[SP_STATUS_MAX];
                st->selected_layer = idx;
                snprintf(msg, sizeof(msg), "Selected layer %u: %s.",
                         (unsigned)(idx + 1u), st->layers[idx].name);
                sp_state_set_status(st, msg);
                return 1;
            }
        }
        if (cmd_id >= SP_CMD_SELECT_LAYER_1 && cmd_id <= SP_CMD_SELECT_LAYER_9) {
            uint32_t idx = (uint32_t)(cmd_id - SP_CMD_SELECT_LAYER_1);
            if (idx < st->layer_count) {
                char msg[SP_STATUS_MAX];
                st->selected_layer = idx;
                snprintf(msg, sizeof(msg), "Selected layer %u: %s.",
                         (unsigned)(idx + 1u), st->layers[idx].name);
                sp_state_set_status(st, msg);
                return 1;
            }
        }
        return 0;
    }
}

void sp_ink_reset(SpInkDraft *d, int width, int height, SpRect clip, uint32_t rev)
{
    if (!d) {
        return;
    }
    memset(d, 0, sizeof(*d));
    d->width = clamp_int(width, 0, SP_INK_MAX_W);
    d->height = clamp_int(height, 0, SP_INK_MAX_H);
    d->clip.x0 = clamp_int(clip.x0, 0, d->width);
    d->clip.y0 = clamp_int(clip.y0, 0, d->height);
    d->clip.x1 = clamp_int(clip.x1, d->clip.x0, d->width);
    d->clip.y1 = clamp_int(clip.y1, d->clip.y0, d->height);
    d->rev = rev;
    d->has_ink = 0;
}

static void ink_span_clipped(SpInkDraft *d, int y, int left, int right)
{
    uint8_t *row;
    int a, b;
    unsigned first, last;
    if (y < d->clip.y0 || y >= d->clip.y1) {
        return;
    }
    if (left < d->clip.x0) left = d->clip.x0;
    if (right >= d->clip.x1) right = d->clip.x1 - 1;
    if (left > right) {
        return;
    }
    row = d->bits[y];
    a = left / 8;
    b = right / 8;
    first = 255u << (left % 8);
    last = 255u >> (7 - (right % 8));
    if (a == b) {
        row[a] |= (uint8_t)(first & last);
    } else {
        row[a] |= (uint8_t)first;
        if (b > a + 1) {
            memset(row + a + 1, 0xFF, (size_t)(b - a - 1));
        }
        row[b] |= (uint8_t)last;
    }
    d->has_ink = 1;
}

void sp_ink_dab(SpInkDraft *d, int cx, int cy, int diameter)
{
    int lo, hi, reach, row;
    if (!d || d->clip.x0 >= d->clip.x1 || d->clip.y0 >= d->clip.y1) {
        return;
    }
    diameter = clamp_int(diameter, 1, SP_BRUSH_MAX);
    lo = (diameter - 1) / 2;
    hi = diameter / 2;
    reach = 0;
    for (row = 0; row <= lo; ++row) {
        int dy = diameter - 1 - 2 * row;
        while (reach < lo && (2 * reach + 1) * (2 * reach + 1) + dy * dy <= diameter * diameter) {
            reach++;
        }
        ink_span_clipped(d, cy - lo + row, cx - reach, cx + reach + hi - lo);
        if (lo - row != row - hi) {
            ink_span_clipped(d, cy + hi - row, cx - reach, cx + reach + hi - lo);
        }
    }
}

void sp_ink_segment(SpInkDraft *d, int x0, int y0, int x1, int y1, int diameter)
{
    int dx, dy, sx, sy, err, steps;
    if (!d) {
        return;
    }
    dx = abs(x1 - x0);
    dy = abs(y1 - y0);
    sx = (x1 > x0) ? 1 : -1;
    sy = (y1 > y0) ? 1 : -1;
    err = dx - dy;
    /* Guard against absurd input deltas stalling the classic event loop. */
    steps = dx + dy + 1;
    if (steps > 4096) {
        steps = 4096;
    }
    while (steps-- > 0) {
        sp_ink_dab(d, x0, y0, diameter);
        if (x0 == x1 && y0 == y1) {
            break;
        }
        {
            int e2 = 2 * err;
            if (e2 > -dy) { err -= dy; x0 += sx; }
            if (e2 < dx)  { err += dx; y0 += sy; }
        }
    }
}

int sp_ink_get(const SpInkDraft *d, int x, int y)
{
    if (!d || x < 0 || x >= d->width || y < 0 || y >= d->height) {
        return 0;
    }
    return (d->bits[y][x / 8] & (1u << (x % 8))) ? 1 : 0;
}

int sp_ink_clear_if_rev_matches(SpInkDraft *d, uint32_t committed_rev)
{
    if (!d || !d->has_ink || d->rev != committed_rev) {
        return 0;
    }
    memset(d->bits, 0, sizeof(d->bits));
    d->has_ink = 0;
    return 1;
}

static void clamp_palette(int screen_w, int screen_h,
                          int *x, int *y, int w, int h)
{
    /* Match PaletteLayout.h margins (top >= 48 for menu+title, bottom >= 28 for Control Strip). */
    int max_x = screen_w - w - 8;
    int max_y = screen_h - h - 28;
    if (*x < 8) *x = 8;
    if (max_x >= 8 && *x > max_x) *x = max_x;
    if (*y < 48) *y = 48;
    if (max_y >= 48 && *y > max_y) *y = max_y;
}

void sp_state_compute_layout(int screen_w, int screen_h, SpLayout *out)
{
    int small_mode;
    int options_h = 34;
    int doc_tab_h = 20;
    int task_bar_h = 24;
    int g;
    if (!out) {
        return;
    }
    memset(out, 0, sizeof(*out));
    /* Leave room for menu bar (20px), title bar (~22px), frame, and Control Strip (26px). */
    small_mode = (screen_w < 776 || screen_h < 564);

    if (small_mode) {
        int bottom_limit = screen_h - 28;
        int tab_y = 22;
        int doc_top = tab_y + doc_tab_h + 24; /* 66: leaves 24px for 22px documentProc title bar */
        int avail_h = bottom_limit - doc_top - (task_bar_h + 2);
        if (avail_h < 280) avail_h = 280;
        out->tools_w = 64;
        out->tools_h = 248;
        out->layers_w = 196;
        out->layers_h = 216;
        out->history_w = 196;
        out->history_h = 156;
        out->options_w = (screen_w > 16) ? (screen_w - 16) : 560;
        if (out->options_w > 560) out->options_w = 560;
        out->options_h = options_h;
        out->options_x = (screen_w - out->options_w) / 2;
        out->options_y = 48;
        out->options_default_vis = 0;

        /* 640x480 compact mode: keep classic Tools (left) and Layers (right)
         * visible by default with the document window cleanly between them.
         * Side margins match clamp_palette (8px) so clamping does not shift them. */
        out->tools_x = 8;
        out->tools_y = doc_top;
        out->layers_x = screen_w - out->layers_w - 8;
        out->layers_y = doc_top;
        out->doc_x = out->tools_x + out->tools_w + 6;
        out->doc_w = out->layers_x - out->doc_x - 6;
        if (out->doc_w < 200) out->doc_w = 200;
        out->doc_y = doc_top;
        out->doc_h = 358;
        if (out->doc_h > avail_h) out->doc_h = avail_h;

        out->doc_tab_x = out->doc_x;
        out->doc_tab_y = tab_y;
        out->doc_tab_w = out->doc_w;
        out->doc_tab_h = doc_tab_h;
        out->doc_tab_default_vis = 1;

        out->task_bar_w = (out->doc_w < 416) ? out->doc_w : 416;
        out->task_bar_h = task_bar_h;
        out->task_bar_x = out->doc_x + (out->doc_w - out->task_bar_w) / 2;
        out->task_bar_y = out->doc_y + out->doc_h + 2;
        if (out->task_bar_y + out->task_bar_h > bottom_limit) {
            out->task_bar_y = bottom_limit - out->task_bar_h;
        }
        out->task_bar_default_vis = 1;

        out->history_x = out->layers_x;
        out->history_y = out->layers_y + 24;
        out->color_w = 196;
        out->color_h = 214;
        out->color_x = out->layers_x;
        out->color_y = out->layers_y;
        out->info_w = 196;
        out->info_h = 168;
        out->info_x = out->layers_x;
        out->info_y = out->layers_y;
        out->tools_default_vis = 1;
        out->layers_default_vis = 1;
        out->history_default_vis = 0;
        out->color_default_vis = 0;
        out->info_default_vis = 0;

        /* 5 tabbed dock group slots; Layers defaults open in compact mode. */
        out->dock_x[SP_DOCK_COLOR]   = out->color_x;
        out->dock_y[SP_DOCK_COLOR]   = out->color_y;
        out->dock_w[SP_DOCK_COLOR]   = out->color_w;
        out->dock_h[SP_DOCK_COLOR]   = out->color_h;
        out->dock_x[SP_DOCK_PROPS]   = out->layers_x;
        out->dock_y[SP_DOCK_PROPS]   = out->layers_y;
        out->dock_w[SP_DOCK_PROPS]   = 196;
        out->dock_h[SP_DOCK_PROPS]   = 168;
        out->dock_x[SP_DOCK_LAYERS]  = out->layers_x;
        out->dock_y[SP_DOCK_LAYERS]  = out->layers_y;
        out->dock_w[SP_DOCK_LAYERS]  = out->layers_w;
        out->dock_h[SP_DOCK_LAYERS]  = out->layers_h;
        out->dock_x[SP_DOCK_HISTORY] = out->history_x;
        out->dock_y[SP_DOCK_HISTORY] = out->history_y;
        out->dock_w[SP_DOCK_HISTORY] = out->history_w;
        out->dock_h[SP_DOCK_HISTORY] = out->history_h;
        out->dock_x[SP_DOCK_NAV]     = out->info_x;
        out->dock_y[SP_DOCK_NAV]     = out->info_y;
        out->dock_w[SP_DOCK_NAV]     = out->info_w;
        out->dock_h[SP_DOCK_NAV]     = out->info_h;
        for (g = 0; g < (int)SP_DOCK_COUNT; ++g) {
            out->dock_default_vis[g] = 0;
        }
        out->dock_default_vis[SP_DOCK_LAYERS] = 1;
    } else {
        /* 800x600 / 1024x768 / 1152x870 / 1200x720+:
         * Tool Options starts at y=48 (matching clamp_palette top >= 48) and ends at 82.
         * Doc tab strip sits at y=90..110 (8px clear of Tool Options bottom border).
         * doc_top=136 leaves 26px so the full 22px doc title bar (114..136) clears tabs. */
        int tools_rail = 64;
        int right_rail = 196;
        int pad = 8;
        int gap = 10;
        int opt_y = 48;
        int tab_y = opt_y + options_h + 8;    /* 90..110 */
        int doc_top = tab_y + doc_tab_h + 26; /* 136: clears 22px title bar + margin */
        int bottom_limit = screen_h - 28;     /* clears Control Strip */
        int avail_ws_h = bottom_limit - doc_top;
        int two_right_rails = (screen_w >= 1120);
        int max_doc_w, max_doc_h, hist_avail, props_y, props_avail, doc_right_edge;

        if (avail_ws_h < 320) avail_ws_h = 320;
        out->tools_w = tools_rail;
        out->tools_h = 248;
        out->layers_w = right_rail;
        out->layers_h = (screen_h <= 620) ? 248 : 256;
        out->history_w = right_rail;
        out->color_w = right_rail;
        out->color_h = 214;
        out->info_w = right_rail;
        out->info_h = 168;

        out->options_x = pad;
        out->options_y = opt_y;
        out->options_h = options_h;
        out->options_w = screen_w - pad * 2;
        if (out->options_w > 760) out->options_w = 760;
        if (out->options_w < 540) out->options_w = (screen_w > pad * 2) ? (screen_w - pad * 2) : 540;

        out->tools_x = pad;
        out->tools_y = doc_top;

        out->layers_x = screen_w - right_rail - pad;
        out->layers_y = doc_top;

        out->history_x = out->layers_x;
        out->history_y = out->layers_y + out->layers_h + 24;
        hist_avail = bottom_limit - out->history_y;
        if (hist_avail > 192) hist_avail = 192;
        if (hist_avail < 120) hist_avail = 120;
        out->history_h = hist_avail;

        out->color_x = out->layers_x - right_rail - gap;
        out->color_y = doc_top;
        out->info_x = out->color_x;
        out->info_y = out->color_y + out->color_h + 24;

        props_y = out->info_y + out->info_h + 24;
        props_avail = bottom_limit - props_y;
        if (props_avail > 180) props_avail = 180;

        if (two_right_rails) {
            /* Dual right rails: inner holds Color/Swatches + Nav/Info/Histogram +
             * Properties/Adjustments/Brushes; outer holds Layers/Channels/Paths +
             * History/Actions. Zero overlap across all 5 dock groups! */
            out->color_default_vis = (out->color_y + out->color_h <= bottom_limit) ? 1 : 0;
            out->info_default_vis = (out->info_y + out->info_h <= bottom_limit) ? 1 : 0;
            doc_right_edge = out->color_x - gap;
        } else {
            /* Single right rail on 800x600 / 1024x768: Color, Info, Props default hidden
             * and toggle cleanly from Window menu without overlapping Layers/History. */
            out->color_default_vis = 0;
            out->info_default_vis = 0;
            doc_right_edge = out->layers_x - gap;
        }

        max_doc_w = doc_right_edge - (out->tools_x + out->tools_w + gap);
        if (max_doc_w > 920) max_doc_w = 920;
        if (max_doc_w < 320) max_doc_w = 320;
        max_doc_h = avail_ws_h - (task_bar_h + 2);
        if (max_doc_h > 640) max_doc_h = 640;
        if (max_doc_h < 280) max_doc_h = avail_ws_h;

        out->doc_x = out->tools_x + out->tools_w + gap;
        out->doc_y = doc_top;
        out->doc_w = max_doc_w;
        out->doc_h = max_doc_h;

        out->doc_tab_x = out->doc_x;
        out->doc_tab_y = tab_y;
        out->doc_tab_w = out->doc_w;
        out->doc_tab_h = doc_tab_h;
        out->doc_tab_default_vis = 1;

        out->task_bar_w = (out->doc_w < 380) ? out->doc_w : 380;
        out->task_bar_h = task_bar_h;
        out->task_bar_x = out->doc_x + (out->doc_w - out->task_bar_w) / 2;
        out->task_bar_y = out->doc_y + out->doc_h + 2;
        if (out->task_bar_y + out->task_bar_h > bottom_limit) {
            out->task_bar_y = bottom_limit - out->task_bar_h;
        }
        out->task_bar_default_vis = 1;

        out->tools_default_vis = 1;
        out->options_default_vis = 1;
        out->layers_default_vis = 1;
        out->history_default_vis = (out->history_y + out->history_h <= bottom_limit) ? 1 : 0;

        /* Populate all 5 tabbed right-dock group rects. */
        out->dock_x[SP_DOCK_COLOR]   = out->color_x;
        out->dock_y[SP_DOCK_COLOR]   = out->color_y;
        out->dock_w[SP_DOCK_COLOR]   = out->color_w;
        out->dock_h[SP_DOCK_COLOR]   = out->color_h;
        out->dock_default_vis[SP_DOCK_COLOR] = out->color_default_vis;

        out->dock_x[SP_DOCK_NAV]     = out->info_x;
        out->dock_y[SP_DOCK_NAV]     = out->info_y;
        out->dock_w[SP_DOCK_NAV]     = out->info_w;
        out->dock_h[SP_DOCK_NAV]     = out->info_h;
        out->dock_default_vis[SP_DOCK_NAV] = out->info_default_vis;

        out->dock_x[SP_DOCK_PROPS]   = out->color_x;
        out->dock_y[SP_DOCK_PROPS]   = (props_avail >= 120) ? props_y : out->color_y;
        out->dock_w[SP_DOCK_PROPS]   = right_rail;
        out->dock_h[SP_DOCK_PROPS]   = (props_avail >= 120) ? props_avail : 168;
        out->dock_default_vis[SP_DOCK_PROPS] =
            (two_right_rails && props_avail >= 120) ? 1 : 0;

        out->dock_x[SP_DOCK_LAYERS]  = out->layers_x;
        out->dock_y[SP_DOCK_LAYERS]  = out->layers_y;
        out->dock_w[SP_DOCK_LAYERS]  = out->layers_w;
        out->dock_h[SP_DOCK_LAYERS]  = out->layers_h;
        out->dock_default_vis[SP_DOCK_LAYERS] = out->layers_default_vis;

        out->dock_x[SP_DOCK_HISTORY] = out->history_x;
        out->dock_y[SP_DOCK_HISTORY] = out->history_y;
        out->dock_w[SP_DOCK_HISTORY] = out->history_w;
        out->dock_h[SP_DOCK_HISTORY] = out->history_h;
        out->dock_default_vis[SP_DOCK_HISTORY] = out->history_default_vis;
    }

    clamp_palette(screen_w, screen_h, &out->tools_x, &out->tools_y,
                  out->tools_w, out->tools_h);
    clamp_palette(screen_w, screen_h, &out->layers_x, &out->layers_y,
                  out->layers_w, out->layers_h);
    clamp_palette(screen_w, screen_h, &out->history_x, &out->history_y,
                  out->history_w, out->history_h);
    clamp_palette(screen_w, screen_h, &out->color_x, &out->color_y,
                  out->color_w, out->color_h);
    clamp_palette(screen_w, screen_h, &out->info_x, &out->info_y,
                  out->info_w, out->info_h);
    clamp_palette(screen_w, screen_h, &out->options_x, &out->options_y,
                  out->options_w, out->options_h);
    for (g = 0; g < (int)SP_DOCK_COUNT; ++g) {
        clamp_palette(screen_w, screen_h, &out->dock_x[g], &out->dock_y[g],
                      out->dock_w[g], out->dock_h[g]);
    }

    out->status_h = 16;
    out->status_y = out->doc_h - out->status_h;
    out->canvas_x = 0;
    out->canvas_y = 0;
    /* Reserve 15px right for vertical scrollbar and 15px bottom for H scrollbar + status strip. */
    out->canvas_w = (out->doc_w > 15) ? (out->doc_w - 15) : out->doc_w;
    out->canvas_h = (out->doc_h > 15) ? (out->doc_h - 15) : out->doc_h;
}

size_t sp_fmt_u64(char buf[24], uint64_t v)
{
    int n = snprintf(buf, 24, "%llu", (unsigned long long)v);
    return n > 0 ? (size_t)n : 0;
}

int sp_fmt_fixed(char buf[24], double v, int decimals)
{
    uint64_t scale = 1u;
    int d;
    int neg = 0;
    double scaled_d;
    uint64_t scaled;
    uint64_t whole;
    uint64_t frac;
    char wbuf[24];
    size_t pos = 0;
    size_t wlen;

    if (decimals < 0) {
        decimals = 0;
    } else if (decimals > 6) {
        decimals = 6;
    }
    for (d = 0; d < decimals; ++d) {
        scale *= 10u;
    }
    if (v < 0.0) {
        neg = 1;
        v = -v;
    }
    scaled_d = v * (double)scale + 0.5;
    if (!(scaled_d >= 0.0)) {
        scaled = 0u;
    } else if (scaled_d >= 99999999999999.0) {
        /* Cap at 14 digits so signed value + decimal + NUL always fits buf[24]. */
        scaled = 99999999999999ULL;
    } else {
        scaled = (uint64_t)scaled_d;
    }
    if (scaled == 0u) {
        neg = 0;
    }
    whole = scaled / scale;
    frac = scaled % scale;
    if (neg) {
        buf[pos++] = '-';
    }
    wlen = sp_fmt_u64(wbuf, whole);
    memcpy(buf + pos, wbuf, wlen);
    pos += wlen;
    if (decimals > 0) {
        char fbuf[8];
        int i;
        buf[pos++] = '.';
        for (i = decimals - 1; i >= 0; --i) {
            fbuf[i] = (char)('0' + (frac % 10u));
            frac /= 10u;
        }
        memcpy(buf + pos, fbuf, (size_t)decimals);
        pos += (size_t)decimals;
    }
    buf[pos] = '\0';
    return (int)pos;
}

static size_t fmt_u64(char buf[24], uint64_t v)
{
    return sp_fmt_u64(buf, v);
}

static int fmt_fixed(char buf[24], double v, int decimals)
{
    return sp_fmt_fixed(buf, v, decimals);
}

int sp_wire_fmt_set_opacity(char *out, size_t cap, uint64_t layer_id, int pct)
{
    int clamped = clamp_int(pct, 0, 100);
    char id_buf[24];
    int n;
    if (!out || cap == 0) {
        return -1;
    }
    fmt_u64(id_buf, layer_id);
    n = snprintf(out, cap, "{\"layer_id\":%s,\"opacity\":%d.%02d}",
                 id_buf, clamped / 100, clamped % 100);
    return (n > 0 && (size_t)n < cap) ? n : -1;
}

int sp_wire_fmt_set_visible(char *out, size_t cap, uint64_t layer_id, int visible)
{
    char id_buf[24];
    int n;
    if (!out || cap == 0) {
        return -1;
    }
    fmt_u64(id_buf, layer_id);
    n = snprintf(out, cap, "{\"layer_id\":%s,\"visible\":%s}",
                 id_buf, visible ? "true" : "false");
    return (n > 0 && (size_t)n < cap) ? n : -1;
}

void sp_stroke_collector_init(SpStrokeCollector *sc, int start_x, int start_y)
{
    if (!sc) {
        return;
    }
    sc->pts[0][0] = (float)start_x;
    sc->pts[0][1] = (float)start_y;
    sc->pts[0][2] = 1.0f;
    sc->count = 1u;
    sc->last_x = start_x;
    sc->last_y = start_y;
    sc->tail_x = start_x;
    sc->tail_y = start_y;
    sc->has_tail = 0;
    sc->min_step = 2;
}

void sp_stroke_collector_push(SpStrokeCollector *sc, int x, int y)
{
    int64_t dx, dy, adx, ady;
    if (!sc) {
        return;
    }
    if (sc->count == 0u) {
        sp_stroke_collector_init(sc, x, y);
        return;
    }
    sc->tail_x = x;
    sc->tail_y = y;
    sc->has_tail = 1;

    dx = (int64_t)x - (int64_t)sc->last_x;
    dy = (int64_t)y - (int64_t)sc->last_y;
    adx = (dx < 0) ? -dx : dx;
    ady = (dy < 0) ? -dy : dy;
    if (adx + ady < (int64_t)sc->min_step) {
        return;
    }

    if (sc->count >= SP_STROKE_COLLECT_MAX) {
        size_t out = 1u;
        size_t i;
        for (i = 2u; i < sc->count; i += 2u) {
            sc->pts[out][0] = sc->pts[i][0];
            sc->pts[out][1] = sc->pts[i][1];
            sc->pts[out][2] = sc->pts[i][2];
            out++;
        }
        sc->count = out;
        sc->min_step = (sc->min_step < 16) ? (sc->min_step * 2) : 32;
    }

    sc->pts[sc->count][0] = (float)x;
    sc->pts[sc->count][1] = (float)y;
    sc->pts[sc->count][2] = 1.0f;
    sc->count++;
    sc->last_x = x;
    sc->last_y = y;
}

void sp_stroke_collector_finish(SpStrokeCollector *sc)
{
    if (!sc || sc->count == 0u) {
        return;
    }
    if (sc->has_tail) {
        if ((float)sc->tail_x != sc->pts[sc->count - 1u][0] ||
            (float)sc->tail_y != sc->pts[sc->count - 1u][1]) {
            if (sc->count < SP_STROKE_COLLECT_MAX) {
                sc->pts[sc->count][0] = (float)sc->tail_x;
                sc->pts[sc->count][1] = (float)sc->tail_y;
                sc->pts[sc->count][2] = 1.0f;
                sc->count++;
            } else {
                sc->pts[SP_STROKE_COLLECT_MAX - 1u][0] = (float)sc->tail_x;
                sc->pts[SP_STROKE_COLLECT_MAX - 1u][1] = (float)sc->tail_y;
                sc->pts[SP_STROKE_COLLECT_MAX - 1u][2] = 1.0f;
            }
        }
        sc->last_x = sc->tail_x;
        sc->last_y = sc->tail_y;
        sc->has_tail = 0;
    }
}

int sp_wire_fmt_apply_stroke(char *out, size_t cap, uint64_t layer_id,
                             const uint8_t rgba[4], int brush_size,
                             const float (*pts)[3], size_t point_count)
{
    char id_buf[24];
    char cbuf[4][24];
    int pos;
    size_t i;
    if (!out || cap == 0 || !rgba || !pts || point_count == 0) {
        return -1;
    }
    brush_size = clamp_int(brush_size, SP_BRUSH_MIN, SP_BRUSH_MAX);
    fmt_u64(id_buf, layer_id);
    for (i = 0; i < 4; ++i) {
        fmt_fixed(cbuf[i], (double)rgba[i] / 255.0, 3);
    }
    pos = snprintf(out, cap,
                   "{\"layer_id\":%s,\"color\":[%s,%s,%s,%s],"
                   "\"size\":%d.0,\"points\":[",
                   id_buf, cbuf[0], cbuf[1], cbuf[2], cbuf[3], brush_size);
    if (pos <= 0 || (size_t)pos >= cap) {
        return -1;
    }
    for (i = 0; i < point_count; ++i) {
        char pbuf[3][24];
        int n;
        fmt_fixed(pbuf[0], (double)pts[i][0], 2);
        fmt_fixed(pbuf[1], (double)pts[i][1], 2);
        fmt_fixed(pbuf[2], (double)pts[i][2], 2);
        n = snprintf(out + pos, cap - (size_t)pos,
                     "%s[%s,%s,%s]",
                     (i > 0) ? "," : "",
                     pbuf[0], pbuf[1], pbuf[2]);
        if (n <= 0 || (size_t)n >= cap - (size_t)pos) {
            return -1;
        }
        pos += n;
    }
    {
        int n = snprintf(out + pos, cap - (size_t)pos, "]}");
        if (n <= 0 || (size_t)n >= cap - (size_t)pos) {
            return -1;
        }
        pos += n;
    }
    return pos;
}

static int append_json_escaped_cstr(char *out, size_t cap, size_t *pos, const char *s)
{
    size_t p;
    if (!out || !pos || !s) return 0;
    p = *pos;
    if (p + 1u >= cap) return 0;
    out[p++] = '"';
    for (; *s; ++s) {
        unsigned char c = (unsigned char)*s;
        if (c == '"' || c == '\\') {
            if (p + 2u >= cap) return 0;
            out[p++] = '\\';
            out[p++] = (char)c;
        } else if (c < 0x20u) {
            static const char kHex[] = "0123456789abcdef";
            if (p + 6u >= cap) return 0;
            out[p++] = '\\';
            out[p++] = 'u';
            out[p++] = '0';
            out[p++] = '0';
            out[p++] = kHex[(c >> 4) & 0xFu];
            out[p++] = kHex[c & 0xFu];
        } else {
            if (p + 1u >= cap) return 0;
            out[p++] = (char)c;
        }
    }
    if (p + 1u >= cap) return 0;
    out[p++] = '"';
    out[p] = '\0';
    *pos = p;
    return 1;
}

int sp_wire_fmt_live_paint_stroke(char *out, size_t cap,
                                  const char *coalesce_key,
                                  uint64_t layer_id,
                                  const uint8_t rgba[4],
                                  int brush_size,
                                  int hardness_pct,
                                  int opacity_pct,
                                  int flow_pct,
                                  int eraser,
                                  const float (*pts)[3],
                                  size_t point_count)
{
    char id_buf[24];
    char cbuf[4][24];
    char hbuf[24], obuf[24], fbuf[24];
    size_t pos = 0;
    int n;
    size_t i;

    if (!out || cap == 0 || !rgba || !pts || point_count == 0) {
        return -1;
    }
    brush_size = clamp_int(brush_size, SP_BRUSH_MIN, SP_BRUSH_MAX);
    hardness_pct = clamp_int(hardness_pct, 0, 100);
    opacity_pct = clamp_int(opacity_pct, 0, 100);
    flow_pct = clamp_int(flow_pct, 0, 100);
    fmt_u64(id_buf, layer_id);
    for (i = 0; i < 4; ++i) {
        fmt_fixed(cbuf[i], (double)rgba[i] / 255.0, 3);
    }
    fmt_fixed(hbuf, (double)hardness_pct / 100.0, 2);
    fmt_fixed(obuf, (double)opacity_pct / 100.0, 2);
    fmt_fixed(fbuf, (double)flow_pct / 100.0, 2);

    n = snprintf(out, cap, "{\"cmd\":\"paint.stroke\"");
    if (n <= 0 || (size_t)n >= cap) {
        return -1;
    }
    pos = (size_t)n;
    if (coalesce_key && coalesce_key[0]) {
        n = snprintf(out + pos, cap - pos, ",\"coalesce\":");
        if (n <= 0 || (size_t)n >= cap - pos) {
            return -1;
        }
        pos += (size_t)n;
        if (!append_json_escaped_cstr(out, cap, &pos, coalesce_key)) {
            return -1;
        }
    }
    n = snprintf(out + pos, cap - pos,
                 ",\"params\":{\"layer_id\":%s,\"color\":[%s,%s,%s,%s],"
                 "\"size\":%d.0,\"hardness\":%s,\"opacity\":%s,\"flow\":%s,"
                 "\"eraser\":%s,\"points\":[",
                 id_buf, cbuf[0], cbuf[1], cbuf[2], cbuf[3],
                 brush_size, hbuf, obuf, fbuf,
                 eraser ? "true" : "false");
    if (n <= 0 || (size_t)n >= cap - pos) {
        return -1;
    }
    pos += (size_t)n;
    for (i = 0; i < point_count; ++i) {
        char pbuf[3][24];
        fmt_fixed(pbuf[0], (double)pts[i][0], 2);
        fmt_fixed(pbuf[1], (double)pts[i][1], 2);
        fmt_fixed(pbuf[2], (double)pts[i][2], 2);
        n = snprintf(out + pos, cap - pos,
                     "%s[%s,%s,%s]",
                     (i > 0) ? "," : "",
                     pbuf[0], pbuf[1], pbuf[2]);
        if (n <= 0 || (size_t)n >= cap - pos) {
            return -1;
        }
        pos += (size_t)n;
    }
    n = snprintf(out + pos, cap - pos, "]}}");
    if (n <= 0 || (size_t)n >= cap - pos) {
        return -1;
    }
    pos += (size_t)n;
    return (int)pos;
}

void sp_wire_fmt_save_read(uint8_t out[8], uint32_t offset, uint32_t len)
{
    if (!out) {
        return;
    }
    /* engine.rs op_save_read expects little-endian (u32 offset, u32 len). */
    out[0] = (uint8_t)(offset & 0xFFu);
    out[1] = (uint8_t)((offset >> 8) & 0xFFu);
    out[2] = (uint8_t)((offset >> 16) & 0xFFu);
    out[3] = (uint8_t)((offset >> 24) & 0xFFu);
    out[4] = (uint8_t)(len & 0xFFu);
    out[5] = (uint8_t)((len >> 8) & 0xFFu);
    out[6] = (uint8_t)((len >> 16) & 0xFFu);
    out[7] = (uint8_t)((len >> 24) & 0xFFu);
}

/* --- Minimal zero-heap bounded JSON scanner for engine.rs replies --- */

typedef struct {
    const char *p;
    const char *end;
} SpJsonCur;

static void json_skip_ws(SpJsonCur *c)
{
    while (c->p < c->end) {
        char ch = *c->p;
        if (ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n') {
            c->p++;
        } else {
            break;
        }
    }
}

static int json_expect(SpJsonCur *c, char ch)
{
    json_skip_ws(c);
    if (c->p >= c->end || *c->p != ch) {
        return 0;
    }
    c->p++;
    return 1;
}

static int json_parse_string(SpJsonCur *c, char *out, size_t cap)
{
    size_t n = 0;
    json_skip_ws(c);
    if (c->p >= c->end || *c->p != '"') {
        return 0;
    }
    c->p++;
    while (c->p < c->end) {
        char ch = *c->p++;
        if (ch == '"') {
            if (out && cap > 0) {
                out[(n < cap - 1) ? n : (cap - 1)] = '\0';
            }
            return 1;
        }
        if (ch == '\\') {
            if (c->p >= c->end) {
                return 0;
            }
            ch = *c->p++;
            if (ch == 'u') {
                int i;
                for (i = 0; i < 4 && c->p < c->end; ++i) {
                    c->p++;
                }
                ch = '?';
            }
        }
        if (out && cap > 1 && n < cap - 1) {
            out[n] = ch;
        }
        n++;
    }
    return 0;
}

static int json_parse_bool(SpJsonCur *c, int *out)
{
    json_skip_ws(c);
    if ((size_t)(c->end - c->p) >= 4 && memcmp(c->p, "true", 4) == 0) {
        c->p += 4;
        if (out) *out = 1;
        return 1;
    }
    if ((size_t)(c->end - c->p) >= 5 && memcmp(c->p, "false", 5) == 0) {
        c->p += 5;
        if (out) *out = 0;
        return 1;
    }
    return 0;
}

static int json_parse_u64(SpJsonCur *c, uint64_t *out)
{
    uint64_t v = 0;
    int any = 0;
    json_skip_ws(c);
    while (c->p < c->end && *c->p >= '0' && *c->p <= '9') {
        uint64_t d = (uint64_t)(*c->p - '0');
        if (v > (UINT64_MAX - d) / 10u) {
            return 0;
        }
        v = v * 10u + d;
        c->p++;
        any = 1;
    }
    if (!any) {
        return 0;
    }
    if (out) *out = v;
    return 1;
}

static int json_parse_i32(SpJsonCur *c, int32_t *out)
{
    int neg = 0;
    uint64_t mag = 0;
    json_skip_ws(c);
    if (c->p < c->end && *c->p == '-') {
        neg = 1;
        c->p++;
    }
    if (!json_parse_u64(c, &mag)) {
        return 0;
    }
    if (neg) {
        if (mag > 2147483648ULL) return 0;
        if (out) *out = (mag == 2147483648ULL) ? INT32_MIN : -(int32_t)mag;
    } else {
        if (mag > 2147483647ULL) return 0;
        if (out) *out = (int32_t)mag;
    }
    return 1;
}

static int json_parse_unit_pct(SpJsonCur *c, uint8_t *out_pct)
{
    uint64_t whole = 0;
    uint64_t frac = 0;
    uint64_t scale = 1;
    int pct;
    json_skip_ws(c);
    if (!json_parse_u64(c, &whole)) {
        return 0;
    }
    if (c->p < c->end && *c->p == '.') {
        c->p++;
        while (c->p < c->end && *c->p >= '0' && *c->p <= '9') {
            if (scale < 1000000u) {
                frac = frac * 10u + (uint64_t)(*c->p - '0');
                scale *= 10u;
            }
            c->p++;
        }
    }
    if (c->p < c->end && (*c->p == 'e' || *c->p == 'E')) {
        c->p++;
        if (c->p < c->end && (*c->p == '+' || *c->p == '-')) c->p++;
        while (c->p < c->end && *c->p >= '0' && *c->p <= '9') c->p++;
        whole = 0;
        frac = 0;
    }
    pct = (int)(whole * 100u + (frac * 100u + scale / 2u) / scale);
    if (out_pct) *out_pct = (uint8_t)clamp_int(pct, 0, 100);
    return 1;
}

static int json_skip_value(SpJsonCur *c, int depth)
{
    char ch;
    if (depth > 16) {
        return 0;
    }
    json_skip_ws(c);
    if (c->p >= c->end) {
        return 0;
    }
    ch = *c->p;
    if (ch == '"') {
        return json_parse_string(c, NULL, 0);
    }
    if (ch == '{') {
        c->p++;
        json_skip_ws(c);
        if (c->p < c->end && *c->p == '}') {
            c->p++;
            return 1;
        }
        for (;;) {
            if (!json_parse_string(c, NULL, 0) || !json_expect(c, ':') ||
                !json_skip_value(c, depth + 1)) {
                return 0;
            }
            json_skip_ws(c);
            if (c->p < c->end && *c->p == ',') {
                c->p++;
                continue;
            }
            return json_expect(c, '}');
        }
    }
    if (ch == '[') {
        c->p++;
        json_skip_ws(c);
        if (c->p < c->end && *c->p == ']') {
            c->p++;
            return 1;
        }
        for (;;) {
            if (!json_skip_value(c, depth + 1)) {
                return 0;
            }
            json_skip_ws(c);
            if (c->p < c->end && *c->p == ',') {
                c->p++;
                continue;
            }
            return json_expect(c, ']');
        }
    }
    if (ch == 't' && (size_t)(c->end - c->p) >= 4 && memcmp(c->p, "true", 4) == 0) {
        c->p += 4;
        return 1;
    }
    if (ch == 'f' && (size_t)(c->end - c->p) >= 5 && memcmp(c->p, "false", 5) == 0) {
        c->p += 5;
        return 1;
    }
    if (ch == 'n' && (size_t)(c->end - c->p) >= 4 && memcmp(c->p, "null", 4) == 0) {
        c->p += 4;
        return 1;
    }
    /* Number */
    if (ch == '-' || (ch >= '0' && ch <= '9')) {
        if (ch == '-') c->p++;
        while (c->p < c->end && *c->p >= '0' && *c->p <= '9') c->p++;
        if (c->p < c->end && *c->p == '.') {
            c->p++;
            while (c->p < c->end && *c->p >= '0' && *c->p <= '9') c->p++;
        }
        if (c->p < c->end && (*c->p == 'e' || *c->p == 'E')) {
            c->p++;
            if (c->p < c->end && (*c->p == '+' || *c->p == '-')) c->p++;
            while (c->p < c->end && *c->p >= '0' && *c->p <= '9') c->p++;
        }
        return 1;
    }
    return 0;
}

static int json_count_array(SpJsonCur *c, uint32_t *out_count)
{
    uint32_t count = 0;
    if (!json_expect(c, '[')) {
        return 0;
    }
    json_skip_ws(c);
    if (c->p < c->end && *c->p == ']') {
        c->p++;
        if (out_count) *out_count = 0;
        return 1;
    }
    for (;;) {
        if (!json_skip_value(c, 1)) {
            return 0;
        }
        count++;
        json_skip_ws(c);
        if (c->p < c->end && *c->p == ',') {
            c->p++;
            continue;
        }
        if (!json_expect(c, ']')) {
            return 0;
        }
        if (out_count) *out_count = count;
        return 1;
    }
}

static int json_parse_layer_obj(SpJsonCur *c, SpInspectInfo *out, int depth)
{
    SpLayer ly;
    char key[40];
    char kind[24];
    int slot = -1;
    if (depth > 8 || !json_expect(c, '{')) {
        return 0;
    }
    memset(&ly, 0, sizeof(ly));
    ly.opacity_pct = 100u;
    ly.fill_opacity_pct = 100u;
    ly.visible = 1u;
    ly.mask_enabled = 1u;
    ly.depth = (uint8_t)depth;
    snprintf(ly.blend_mode, sizeof(ly.blend_mode), "Normal");
    if (out->parsed_layers < SP_MAX_LAYERS) {
        slot = (int)out->parsed_layers++;
    }
    json_skip_ws(c);
    if (c->p < c->end && *c->p == '}') {
        c->p++;
        if (slot >= 0) out->layers[slot] = ly;
        return 1;
    }
    for (;;) {
        if (!json_parse_string(c, key, sizeof(key)) || !json_expect(c, ':')) {
            return 0;
        }
        if (strcmp(key, "id") == 0) {
            uint64_t id = 0;
            if (!json_parse_u64(c, &id)) return 0;
            ly.id = id;
        } else if (strcmp(key, "name") == 0) {
            if (!json_parse_string(c, ly.name, sizeof(ly.name))) return 0;
        } else if (strcmp(key, "blend_mode") == 0) {
            if (!json_parse_string(c, ly.blend_mode, sizeof(ly.blend_mode))) return 0;
        } else if (strcmp(key, "kind") == 0) {
            if (!json_parse_string(c, kind, sizeof(kind))) return 0;
            if (strcmp(kind, "group") == 0 || strcmp(kind, "Group") == 0) ly.is_group = 1u;
            else if (strcmp(kind, "text") == 0 || strcmp(kind, "Type") == 0) ly.is_text = 1u;
            else if (strcmp(kind, "Adjustment") == 0) ly.is_adjustment = 1u;
            else if (strcmp(kind, "Shape") == 0) ly.is_shape = 1u;
        } else if (strcmp(key, "visible") == 0) {
            int vis = 1;
            if (!json_parse_bool(c, &vis)) return 0;
            ly.visible = (uint8_t)(vis ? 1 : 0);
        } else if (strcmp(key, "opacity") == 0) {
            if (!json_parse_unit_pct(c, &ly.opacity_pct)) return 0;
        } else if (strcmp(key, "fill_opacity") == 0) {
            if (!json_parse_unit_pct(c, &ly.fill_opacity_pct)) return 0;
        } else if (strcmp(key, "has_mask") == 0) {
            int hm = 0;
            if (!json_parse_bool(c, &hm)) return 0;
            ly.has_mask = (uint8_t)(hm ? 1 : 0);
        } else if (strcmp(key, "mask_enabled") == 0) {
            json_skip_ws(c);
            if ((size_t)(c->end - c->p) >= 4 && memcmp(c->p, "null", 4) == 0) {
                c->p += 4;
            } else {
                int me = 1;
                if (!json_parse_bool(c, &me)) return 0;
                ly.mask_enabled = (uint8_t)(me ? 1 : 0);
            }
        } else if (strcmp(key, "children") == 0) {
            /* Commit parent layer first so children follow cleanly in display order. */
            if (slot >= 0) {
                out->layers[slot] = ly;
                slot = -1;
            }
            if (!json_expect(c, '[')) return 0;
            json_skip_ws(c);
            if (c->p < c->end && *c->p == ']') {
                c->p++;
            } else {
                for (;;) {
                    if (!json_parse_layer_obj(c, out, depth + 1)) return 0;
                    json_skip_ws(c);
                    if (c->p < c->end && *c->p == ',') {
                        c->p++;
                        continue;
                    }
                    if (!json_expect(c, ']')) return 0;
                    break;
                }
            }
        } else {
            if (!json_skip_value(c, depth + 1)) return 0;
        }
        json_skip_ws(c);
        if (c->p < c->end && *c->p == ',') {
            c->p++;
            continue;
        }
        if (!json_expect(c, '}')) return 0;
        break;
    }
    if (slot >= 0) {
        out->layers[slot] = ly;
    }
    return 1;
}

int sp_wire_parse_caps(const char *json, size_t len, SpCapsInfo *out)
{
    SpJsonCur c;
    char key[40];
    if (!json || len == 0 || !out) {
        return 0;
    }
    memset(out, 0, sizeof(*out));
    c.p = json;
    c.end = json + len;
    if (!json_expect(&c, '{')) {
        return 0;
    }
    json_skip_ws(&c);
    if (c.p < c.end && *c.p == '}') {
        return 0;
    }
    for (;;) {
        if (!json_parse_string(&c, key, sizeof(key)) || !json_expect(&c, ':')) {
            return 0;
        }
        if (strcmp(key, "photocraft_version") == 0) {
            if (!json_parse_string(&c, out->photocraft_version, sizeof(out->photocraft_version))) return 0;
        } else if (strcmp(key, "engine_variant") == 0) {
            if (!json_parse_string(&c, out->engine_variant, sizeof(out->engine_variant))) return 0;
        } else if (strcmp(key, "engine_build") == 0) {
            if (!json_parse_string(&c, out->engine_build, sizeof(out->engine_build))) return 0;
        } else if (strcmp(key, "abi_version") == 0) {
            uint64_t v = 0;
            if (!json_parse_u64(&c, &v)) return 0;
            out->abi_version = (uint32_t)v;
        } else if (strcmp(key, "stream_chunk_bytes") == 0) {
            uint64_t v = 0;
            if (!json_parse_u64(&c, &v)) return 0;
            out->stream_chunk_bytes = (uint32_t)v;
        } else if (strcmp(key, "max_tile_dim") == 0) {
            uint64_t v = 0;
            if (!json_parse_u64(&c, &v)) return 0;
            out->max_tile_dim = (uint32_t)v;
        } else {
            if (!json_skip_value(&c, 1)) return 0;
        }
        json_skip_ws(&c);
        if (c.p < c.end && *c.p == ',') {
            c.p++;
            continue;
        }
        if (!json_expect(&c, '}')) return 0;
        break;
    }
    return (out->abi_version > 0 && out->engine_variant[0] != '\0');
}

int sp_wire_parse_inspect(const char *json, size_t len, SpInspectInfo *out)
{
    SpJsonCur c;
    char key[40];
    if (!json || len == 0 || !out) {
        return 0;
    }
    memset(out, 0, sizeof(*out));
    c.p = json;
    c.end = json + len;
    if (!json_expect(&c, '{')) {
        return 0;
    }
    json_skip_ws(&c);
    if (c.p < c.end && *c.p == '}') {
        return 0;
    }
    for (;;) {
        if (!json_parse_string(&c, key, sizeof(key)) || !json_expect(&c, ':')) {
            return 0;
        }
        if (strcmp(key, "handle") == 0) {
            uint64_t v = 0;
            if (!json_parse_u64(&c, &v)) return 0;
            out->handle = (uint32_t)v;
        } else if (strcmp(key, "revision") == 0) {
            uint64_t v = 0;
            if (!json_parse_u64(&c, &v)) return 0;
            out->revision = (uint32_t)v;
        } else if (strcmp(key, "width") == 0) {
            uint64_t v = 0;
            if (!json_parse_u64(&c, &v)) return 0;
            out->width = (uint32_t)v;
        } else if (strcmp(key, "height") == 0) {
            uint64_t v = 0;
            if (!json_parse_u64(&c, &v)) return 0;
            out->height = (uint32_t)v;
        } else if (strcmp(key, "layer_count") == 0) {
            uint64_t v = 0;
            if (!json_parse_u64(&c, &v)) return 0;
            out->layer_count = (uint32_t)v;
        } else if (strcmp(key, "icc_bytes") == 0) {
            uint64_t v = 0;
            if (!json_parse_u64(&c, &v)) return 0;
            out->icc_bytes = (uint32_t)v;
        } else if (strcmp(key, "has_icc") == 0) {
            if (!json_parse_bool(&c, &out->has_icc)) return 0;
        } else if (strcmp(key, "undo_depth") == 0) {
            uint64_t v = 0;
            if (!json_parse_u64(&c, &v)) return 0;
            out->undo_depth = (uint32_t)v;
        } else if (strcmp(key, "redo_depth") == 0) {
            uint64_t v = 0;
            if (!json_parse_u64(&c, &v)) return 0;
            out->redo_depth = (uint32_t)v;
        } else if (strcmp(key, "active_layer_id") == 0) {
            json_skip_ws(&c);
            if ((size_t)(c.end - c.p) >= 4 && memcmp(c.p, "null", 4) == 0) {
                c.p += 4;
            } else {
                uint64_t v = 0;
                if (!json_parse_u64(&c, &v)) return 0;
                out->active_layer_id = v;
                out->has_active_layer_id = 1;
            }
        } else if (strcmp(key, "has_selection") == 0) {
            if (!json_parse_bool(&c, &out->has_selection)) return 0;
        } else if (strcmp(key, "has_preview") == 0) {
            if (!json_parse_bool(&c, &out->has_preview)) return 0;
        } else if (strcmp(key, "view_scale") == 0) {
            uint64_t n = 1, d = 1;
            if (!json_expect(&c, '[')) return 0;
            if (!json_parse_u64(&c, &n) || !json_expect(&c, ',') || !json_parse_u64(&c, &d)) return 0;
            if (!json_expect(&c, ']')) return 0;
            out->view_scale_num = (uint32_t)(n ? n : 1);
            out->view_scale_den = (uint32_t)(d ? d : 1);
        } else if (strcmp(key, "history_index") == 0) {
            uint64_t v = 0;
            if (!json_parse_u64(&c, &v)) return 0;
            out->history_index = (uint32_t)v;
        } else if (strcmp(key, "history_len") == 0) {
            uint64_t v = 0;
            if (!json_parse_u64(&c, &v)) return 0;
            out->history_len = (uint32_t)v;
        } else if (strcmp(key, "history") == 0) {
            if (!json_expect(&c, '[')) return 0;
            json_skip_ws(&c);
            if (c.p < c.end && *c.p == ']') {
                c.p++;
            } else {
                for (;;) {
                    SpHistoryItem hi;
                    char hk[24];
                    memset(&hi, 0, sizeof(hi));
                    if (!json_expect(&c, '{')) return 0;
                    json_skip_ws(&c);
                    if (c.p < c.end && *c.p == '}') {
                        c.p++;
                    } else {
                        for (;;) {
                            if (!json_parse_string(&c, hk, sizeof(hk)) || !json_expect(&c, ':')) return 0;
                            if (strcmp(hk, "index") == 0) {
                                uint64_t v = 0;
                                if (!json_parse_u64(&c, &v)) return 0;
                                hi.index = (uint32_t)v;
                            } else if (strcmp(hk, "label") == 0) {
                                if (!json_parse_string(&c, hi.label, sizeof(hi.label))) return 0;
                            } else if (strcmp(hk, "active") == 0) {
                                int a = 0;
                                if (!json_parse_bool(&c, &a)) return 0;
                                hi.active = (uint8_t)(a ? 1 : 0);
                            } else {
                                if (!json_skip_value(&c, 2)) return 0;
                            }
                            json_skip_ws(&c);
                            if (c.p < c.end && *c.p == ',') { c.p++; continue; }
                            if (!json_expect(&c, '}')) return 0;
                            break;
                        }
                    }
                    if (out->parsed_history < SP_MAX_HISTORY) {
                        out->history[out->parsed_history++] = hi;
                    }
                    json_skip_ws(&c);
                    if (c.p < c.end && *c.p == ',') { c.p++; continue; }
                    if (!json_expect(&c, ']')) return 0;
                    break;
                }
            }
        } else if (strcmp(key, "unsupported_features") == 0 ||
                   strcmp(key, "lossy_save_risks") == 0) {
            uint32_t cnt = 0;
            if (!json_count_array(&c, &cnt)) return 0;
            out->warning_count += cnt;
        } else if (strcmp(key, "layers") == 0) {
            if (!json_expect(&c, '[')) return 0;
            json_skip_ws(&c);
            if (c.p < c.end && *c.p == ']') {
                c.p++;
            } else {
                for (;;) {
                    if (!json_parse_layer_obj(&c, out, 0)) return 0;
                    json_skip_ws(&c);
                    if (c.p < c.end && *c.p == ',') {
                        c.p++;
                        continue;
                    }
                    if (!json_expect(&c, ']')) return 0;
                    break;
                }
            }
        } else {
            if (!json_skip_value(&c, 1)) return 0;
        }
        json_skip_ws(&c);
        if (c.p < c.end && *c.p == ',') {
            c.p++;
            continue;
        }
        if (!json_expect(&c, '}')) return 0;
        break;
    }
    return (out->handle > 0 && out->width > 0 && out->height > 0);
}

int sp_wire_parse_edit_reply(const char *json, size_t len, SpEditReplyInfo *out)
{
    SpJsonCur c;
    char key[40];
    int saw_rev = 0;
    if (!json || len == 0 || !out) {
        return 0;
    }
    memset(out, 0, sizeof(*out));
    c.p = json;
    c.end = json + len;
    if (!json_expect(&c, '{')) {
        return 0;
    }
    json_skip_ws(&c);
    if (c.p < c.end && *c.p == '}') {
        return 0;
    }
    for (;;) {
        if (!json_parse_string(&c, key, sizeof(key)) || !json_expect(&c, ':')) {
            return 0;
        }
        if (strcmp(key, "revision") == 0) {
            uint64_t v = 0;
            if (!json_parse_u64(&c, &v)) return 0;
            out->revision = (uint32_t)v;
            saw_rev = 1;
        } else if (strcmp(key, "undo_depth") == 0) {
            uint64_t v = 0;
            if (!json_parse_u64(&c, &v)) return 0;
            out->undo_depth = (uint32_t)v;
        } else if (strcmp(key, "redo_depth") == 0) {
            uint64_t v = 0;
            if (!json_parse_u64(&c, &v)) return 0;
            out->redo_depth = (uint32_t)v;
        } else if (strcmp(key, "dirty_rect") == 0) {
            int i;
            if (!json_expect(&c, '[')) return 0;
            for (i = 0; i < 4; ++i) {
                if (!json_parse_i32(&c, &out->dirty_rect[i])) return 0;
                if (i < 3 && !json_expect(&c, ',')) return 0;
            }
            if (!json_expect(&c, ']')) return 0;
            out->has_dirty_rect = 1;
        } else {
            if (!json_skip_value(&c, 1)) return 0;
        }
        json_skip_ws(&c);
        if (c.p < c.end && *c.p == ',') {
            c.p++;
            continue;
        }
        if (!json_expect(&c, '}')) return 0;
        break;
    }
    return saw_rev;
}

void sp_state_apply_inspect_ex(SpAppState *st, const SpInspectInfo *info,
                               const char *doc_name, int preserve_dirty)
{
    uint32_t i;
    SpRect full;
    int prev_dirty;
    if (!st || !info) {
        return;
    }
    prev_dirty = st->dirty;
    st->doc_loaded = 1;
    st->closing = 0;
    snprintf(st->doc_name, sizeof(st->doc_name), "%s",
             (doc_name && doc_name[0]) ? doc_name : "Untitled.pcraft");
    st->doc_w = info->width;
    st->doc_h = info->height;
    st->doc_rev = info->revision;
    /* Immediately bump Info/Navigator generation so panel dims never stay stale
     * after Canvas Size, Image Size, Crop, or reopen. */
    st->info_gen++;
    st->info_dirty = 1;
    st->thumbs.minimap_dirty = 1u;
    st->dirty = preserve_dirty ? (prev_dirty ? 1 : 0) : 0;
    if (!preserve_dirty) {
        st->has_saved_copy = 0;
        st->last_saved_copy_rev = 0;
    }
    st->undo_depth = (info->undo_depth <= SP_MAX_UNDO_DEPTH) ? info->undo_depth : SP_MAX_UNDO_DEPTH;
    st->redo_depth = (info->redo_depth <= SP_MAX_UNDO_DEPTH) ? info->redo_depth : SP_MAX_UNDO_DEPTH;
    st->layer_count = (info->parsed_layers <= SP_MAX_LAYERS) ? info->parsed_layers : SP_MAX_LAYERS;
    for (i = 0; i < st->layer_count; ++i) {
        st->layers[i] = info->layers[i];
    }
    /* Select the matching active_layer_id, or last non-group raster layer. */
    st->selected_layer = 0;
    if (info->has_active_layer_id) {
        for (i = 0; i < st->layer_count; ++i) {
            if (st->layers[i].id == info->active_layer_id) {
                st->selected_layer = i;
                break;
            }
        }
    } else {
        for (i = 0; i < st->layer_count; ++i) {
            if (!st->layers[i].is_group) {
                st->selected_layer = i;
            }
        }
    }
    st->has_selection = info->has_selection;
    st->has_preview = info->has_preview;
    if (info->view_scale_num > 0 && info->view_scale_den > 0) {
        st->view_scale_num = info->view_scale_num;
        st->view_scale_den = info->view_scale_den;
    }
    st->history_len = (info->parsed_history <= SP_MAX_HISTORY) ? info->parsed_history : SP_MAX_HISTORY;
    st->history_index = info->history_index;
    for (i = 0; i < st->history_len; ++i) {
        st->history[i] = info->history[i];
    }
    if (!preserve_dirty) {
        st->pan_x = 0;
        st->pan_y = 0;
    }
    st->viewport_gen++;
    full.x0 = 0;
    full.y0 = 0;
    full.x1 = (st->doc_w < (uint32_t)SP_INK_MAX_W) ? (int)st->doc_w : SP_INK_MAX_W;
    full.y1 = (st->doc_h < (uint32_t)SP_INK_MAX_H) ? (int)st->doc_h : SP_INK_MAX_H;
    sp_ink_reset(&st->ink, full.x1, full.y1, full, st->doc_rev);
}

void sp_state_apply_inspect(SpAppState *st, const SpInspectInfo *info, const char *doc_name)
{
    sp_state_apply_inspect_ex(st, info, doc_name, 0);
}

size_t sp_utf8_to_macroman(const char *in, char *out, size_t cap)
{
    size_t pos = 0;
    const unsigned char *p = (const unsigned char *)in;
    if (!out || cap == 0) return 0;
    if (!in) { out[0] = '\0'; return 0; }
    while (*p && pos + 1u < cap) {
        unsigned char b = *p;
        if (b < 0x80u) {
            out[pos++] = (char)b;
            p++;
        } else if (b == 0xE2u && p[1] == 0x80u && p[2] == 0xA6u) {
            /* U+2026 HORIZONTAL ELLIPSIS -> MacRoman 0xC9 */
            out[pos++] = (char)0xC9u;
            p += 3;
        } else if (b == 0xE2u && p[1] == 0x80u && p[2] == 0x98u) {
            out[pos++] = (char)0xD4u; /* left single quote */
            p += 3;
        } else if (b == 0xE2u && p[1] == 0x80u && p[2] == 0x99u) {
            out[pos++] = (char)0xD5u; /* right single quote */
            p += 3;
        } else if (b == 0xE2u && p[1] == 0x80u && p[2] == 0x9Cu) {
            out[pos++] = (char)0xD2u; /* left double quote */
            p += 3;
        } else if (b == 0xE2u && p[1] == 0x80u && p[2] == 0x9Du) {
            out[pos++] = (char)0xD3u; /* right double quote */
            p += 3;
        } else if (b == 0xE2u && p[1] == 0x80u && p[2] == 0x93u) {
            out[pos++] = (char)0xD0u; /* en dash */
            p += 3;
        } else if (b == 0xE2u && p[1] == 0x80u && p[2] == 0x94u) {
            out[pos++] = (char)0xD1u; /* em dash */
            p += 3;
        } else if (b == 0xC2u && p[1] == 0xB0u) {
            out[pos++] = (char)0xA1u; /* degree symbol */
            p += 2;
        } else if (b == 0xC2u && p[1] == 0xA0u) {
            out[pos++] = ' '; /* NBSP */
            p += 2;
        } else if (b == 0xC3u && p[1] == 0x97u) {
            out[pos++] = 'x'; /* multiplication sign */
            p += 2;
        } else {
            /* Skip only valid UTF-8 continuation bytes so malformed lead bytes
               never swallow following ASCII bytes. */
            if ((b & 0xE0u) == 0xC0u && (p[1] & 0xC0u) == 0x80u) {
                p += 2;
            } else if ((b & 0xF0u) == 0xE0u && (p[1] & 0xC0u) == 0x80u &&
                       (p[2] & 0xC0u) == 0x80u) {
                p += 3;
            } else if ((b & 0xF8u) == 0xF0u && (p[1] & 0xC0u) == 0x80u &&
                       (p[2] & 0xC0u) == 0x80u && (p[3] & 0xC0u) == 0x80u) {
                p += 4;
            } else {
                p += 1;
            }
            out[pos++] = '?';
        }
    }
    out[pos] = '\0';
    return pos;
}

static int eq_ascii_ci(char a, char b)
{
    if (a >= 'A' && a <= 'Z') a = (char)(a - 'A' + 'a');
    if (b >= 'A' && b <= 'Z') b = (char)(b - 'A' + 'a');
    return a == b;
}

static int ends_with_ci(const char *s, size_t len, const char *suf)
{
    size_t slen = strlen(suf);
    size_t i;
    if (len < slen) return 0;
    for (i = 0; i < slen; ++i) {
        if (!eq_ascii_ci(s[len - slen + i], suf[i])) return 0;
    }
    return 1;
}

void sp_strip_doc_ext(const char *name, char *out, size_t cap)
{
    static const char *const kExts[] = {
        ".pcraft", ".jpeg", ".tiff", ".webp", ".png", ".jpg",
        ".tif", ".gif", ".bmp", ".psd", ".psb"
    };
    size_t len, i;
    if (!out || cap == 0) return;
    if (!name || !name[0]) {
        snprintf(out, cap, "Untitled");
        return;
    }
    len = strlen(name);
    for (i = 0; i < sizeof(kExts) / sizeof(kExts[0]); ++i) {
        if (ends_with_ci(name, len, kExts[i])) {
            size_t el = strlen(kExts[i]);
            if (len > el) len -= el;
            break;
        }
    }
    if (len >= cap) len = cap - 1u;
    memcpy(out, name, len);
    out[len] = '\0';
}

int sp_wire_parse_selection_outline(const char *json, size_t len, SpSelOutline *out)
{
    SpJsonCur c;
    char key[24];
    if (!json || len == 0 || !out) {
        return 0;
    }
    memset(out, 0, sizeof(*out));
    c.p = json;
    c.end = json + len;
    if (!json_expect(&c, '{')) return 0;
    json_skip_ws(&c);
    if (c.p < c.end && *c.p == '}') return 0;
    for (;;) {
        if (!json_parse_string(&c, key, sizeof(key)) || !json_expect(&c, ':')) return 0;
        if (strcmp(key, "has_selection") == 0) {
            if (!json_parse_bool(&c, &out->has_selection)) return 0;
        } else if (strcmp(key, "truncated") == 0) {
            if (!json_parse_bool(&c, &out->truncated)) return 0;
        } else if (strcmp(key, "bounds") == 0) {
            json_skip_ws(&c);
            if ((size_t)(c.end - c.p) >= 4 && memcmp(c.p, "null", 4) == 0) {
                c.p += 4;
            } else {
                int i;
                if (!json_expect(&c, '[')) return 0;
                for (i = 0; i < 4; ++i) {
                    if (!json_parse_i32(&c, &out->bounds[i])) return 0;
                    if (i < 3 && !json_expect(&c, ',')) return 0;
                }
                if (!json_expect(&c, ']')) return 0;
            }
        } else if (strcmp(key, "segments") == 0) {
            if (!json_expect(&c, '[')) return 0;
            json_skip_ws(&c);
            if (c.p < c.end && *c.p == ']') {
                c.p++;
            } else {
                for (;;) {
                    int32_t v[4];
                    int i;
                    if (!json_expect(&c, '[')) return 0;
                    for (i = 0; i < 4; ++i) {
                        if (!json_parse_i32(&c, &v[i])) return 0;
                        if (i < 3 && !json_expect(&c, ',')) return 0;
                    }
                    if (!json_expect(&c, ']')) return 0;
                    if (out->seg_count < SP_MAX_SEL_SEGMENTS) {
                        out->segs[out->seg_count].x0 = v[0];
                        out->segs[out->seg_count].y0 = v[1];
                        out->segs[out->seg_count].x1 = v[2];
                        out->segs[out->seg_count].y1 = v[3];
                        out->seg_count++;
                    }
                    json_skip_ws(&c);
                    if (c.p < c.end && *c.p == ',') { c.p++; continue; }
                    if (!json_expect(&c, ']')) return 0;
                    break;
                }
            }
        } else {
            if (!json_skip_value(&c, 1)) return 0;
        }
        json_skip_ws(&c);
        if (c.p < c.end && *c.p == ',') { c.p++; continue; }
        if (!json_expect(&c, '}')) return 0;
        break;
    }
    return 1;
}

/*
 * Fast 32-bit opaque pixel swizzle (Speedup #3):
 * - On big-endian PowerPC, RGBA bytes [R,G,B,A] in a 32-bit word satisfy
 *   (w >> 8) | 0xFF000000u == [0xFF,R,G,B] in a single shift+OR.
 * - On little-endian hosts, memcpy loads 0xAA_BB_GG_RR so
 *   ((w & 0x00FFFFFFu) << 8) | 0x000000FFu stores memory bytes [0xFF,R,G,B].
 * - Fully transparent pixels (a == 0) write solid checkerboard gray directly.
 */
void sp_rgba8_to_qd_argb(const uint8_t *src_rgba, uint8_t *dst_argb,
                         uint32_t width, uint32_t height,
                         size_t dst_stride, uint32_t origin_x, uint32_t origin_y)
{
    uint32_t y;
    if (!src_rgba || !dst_argb || dst_stride < (size_t)width * 4u) {
        return;
    }
    for (y = 0; y < height; ++y) {
        const uint8_t *s = src_rgba + (size_t)y * (size_t)width * 4u;
        uint8_t *d = dst_argb + (size_t)y * dst_stride;
        uint32_t gy = (origin_y + y) >> 4;
        uint32_t x;
        for (x = 0; x < width; ++x) {
            uint32_t w;
            uint32_t out_w;
            memcpy(&w, s, 4);
#if defined(__BIG_ENDIAN__) || (defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__) || defined(__PPC__) || defined(__powerpc__)
            if ((w & 0xFFu) == 0xFFu) {
                out_w = (w >> 8) | 0xFF000000u;
                memcpy(d, &out_w, 4);
                s += 4;
                d += 4;
                continue;
            }
#else
            if ((w & 0xFF000000u) == 0xFF000000u) {
                out_w = ((w & 0x00FFFFFFu) << 8) | 0x000000FFu;
                memcpy(d, &out_w, 4);
                s += 4;
                d += 4;
                continue;
            }
#endif
            {
                uint32_t a = s[3];
                uint32_t bg = ((((origin_x + x) >> 4) + gy) & 1u) ? 0xE4u : 0xF2u;
                d[0] = 0xFFu;
                if (a == 0u) {
                    d[1] = (uint8_t)bg;
                    d[2] = (uint8_t)bg;
                    d[3] = (uint8_t)bg;
                } else {
                    d[1] = (uint8_t)((s[0] * a + bg * (255u - a) + 127u) / 255u);
                    d[2] = (uint8_t)((s[1] * a + bg * (255u - a) + 127u) / 255u);
                    d[3] = (uint8_t)((s[2] * a + bg * (255u - a) + 127u) / 255u);
                }
            }
            s += 4;
            d += 4;
        }
    }
}

const char *sp_tool_name(SpTool tool)
{
    switch (tool) {
    case SP_TOOL_MOVE:            return "Move";
    case SP_TOOL_BRUSH:           return "Brush";
    case SP_TOOL_ERASER:          return "Eraser";
    case SP_TOOL_MARQUEE_RECT:    return "Rect Marquee";
    case SP_TOOL_MARQUEE_ELLIPSE: return "Ellipse Marquee";
    case SP_TOOL_LASSO:           return "Lasso";
    case SP_TOOL_MAGIC_WAND:      return "Magic Wand";
    case SP_TOOL_CROP:            return "Crop";
    case SP_TOOL_BUCKET:          return "Paint Bucket";
    case SP_TOOL_GRADIENT:        return "Gradient";
    case SP_TOOL_EYEDROPPER:      return "Eyedropper";
    case SP_TOOL_TYPE:            return "Type";
    case SP_TOOL_HAND:            return "Hand";
    case SP_TOOL_ZOOM:            return "Zoom";
    case SP_TOOL_PENCIL:          return "Pencil";
    case SP_TOOL_CLONE_STAMP:     return "Clone Stamp";
    case SP_TOOL_SPOT_HEALING:    return "Spot Healing";
    case SP_TOOL_HEALING:         return "Healing";
    case SP_TOOL_DODGE:           return "Dodge";
    case SP_TOOL_BURN:            return "Burn";
    case SP_TOOL_SPONGE:          return "Sponge";
    case SP_TOOL_BLUR_BRUSH:      return "Blur Brush";
    case SP_TOOL_SHARPEN_BRUSH:   return "Sharpen Brush";
    case SP_TOOL_SMUDGE:          return "Smudge";
    case SP_TOOL_BG_ERASER:       return "Background Eraser";
    case SP_TOOL_MAGIC_ERASER:    return "Magic Eraser";
    case SP_TOOL_COLOR_REPLACE:   return "Color Replacement";
    case SP_TOOL_POLYGON_LASSO:   return "Polygon Lasso";
    case SP_TOOL_QUICK_SELECT:    return "Quick Selection";
    case SP_TOOL_PEN:             return "Pen";
    case SP_TOOL_PATH_SELECT:     return "Path Selection";
    case SP_TOOL_SHAPE_RECT:      return "Rect Shape";
    case SP_TOOL_SHAPE_ELLIPSE:   return "Ellipse Shape";
    case SP_TOOL_SHAPE_POLYGON:   return "Polygon Shape";
    case SP_TOOL_SHAPE_LINE:      return "Line Shape";
    default:                      return "Unknown";
    }
}

/* --- M7 flyout tool groups --- */

typedef struct {
    const char *name;
    uint32_t    count;
    SpTool      members[4];
} SpToolGroupDef;

static const SpToolGroupDef kToolGroups[SP_TGROUP_COUNT] = {
    { "Move",        1u, { SP_TOOL_MOVE,            SP_TOOL_MOVE,            SP_TOOL_MOVE,            SP_TOOL_MOVE } },
    { "Marquee",     2u, { SP_TOOL_MARQUEE_RECT,    SP_TOOL_MARQUEE_ELLIPSE, SP_TOOL_MARQUEE_RECT,    SP_TOOL_MARQUEE_RECT } },
    { "Lasso",       2u, { SP_TOOL_LASSO,           SP_TOOL_POLYGON_LASSO,   SP_TOOL_LASSO,           SP_TOOL_LASSO } },
    { "Select",      2u, { SP_TOOL_MAGIC_WAND,      SP_TOOL_QUICK_SELECT,    SP_TOOL_MAGIC_WAND,      SP_TOOL_MAGIC_WAND } },
    { "Crop",        1u, { SP_TOOL_CROP,            SP_TOOL_CROP,            SP_TOOL_CROP,            SP_TOOL_CROP } },
    { "Eyedropper",  1u, { SP_TOOL_EYEDROPPER,      SP_TOOL_EYEDROPPER,      SP_TOOL_EYEDROPPER,      SP_TOOL_EYEDROPPER } },
    { "Healing",     2u, { SP_TOOL_SPOT_HEALING,    SP_TOOL_HEALING,         SP_TOOL_SPOT_HEALING,    SP_TOOL_SPOT_HEALING } },
    { "Brush",       3u, { SP_TOOL_BRUSH,           SP_TOOL_PENCIL,          SP_TOOL_COLOR_REPLACE,   SP_TOOL_BRUSH } },
    { "Clone Stamp", 1u, { SP_TOOL_CLONE_STAMP,     SP_TOOL_CLONE_STAMP,     SP_TOOL_CLONE_STAMP,     SP_TOOL_CLONE_STAMP } },
    { "Eraser",      3u, { SP_TOOL_ERASER,          SP_TOOL_BG_ERASER,       SP_TOOL_MAGIC_ERASER,    SP_TOOL_ERASER } },
    { "Fill",        2u, { SP_TOOL_BUCKET,          SP_TOOL_GRADIENT,        SP_TOOL_BUCKET,          SP_TOOL_BUCKET } },
    { "Blur",        3u, { SP_TOOL_BLUR_BRUSH,      SP_TOOL_SHARPEN_BRUSH,   SP_TOOL_SMUDGE,          SP_TOOL_BLUR_BRUSH } },
    { "Tone",        3u, { SP_TOOL_DODGE,           SP_TOOL_BURN,            SP_TOOL_SPONGE,          SP_TOOL_DODGE } },
    { "Pen",         2u, { SP_TOOL_PEN,             SP_TOOL_PATH_SELECT,     SP_TOOL_PEN,             SP_TOOL_PEN } },
    { "Type",        1u, { SP_TOOL_TYPE,            SP_TOOL_TYPE,            SP_TOOL_TYPE,            SP_TOOL_TYPE } },
    { "Shape",       4u, { SP_TOOL_SHAPE_RECT,      SP_TOOL_SHAPE_ELLIPSE,   SP_TOOL_SHAPE_POLYGON,   SP_TOOL_SHAPE_LINE } },
    { "Hand",        1u, { SP_TOOL_HAND,            SP_TOOL_HAND,            SP_TOOL_HAND,            SP_TOOL_HAND } },
    { "Zoom",        1u, { SP_TOOL_ZOOM,            SP_TOOL_ZOOM,            SP_TOOL_ZOOM,            SP_TOOL_ZOOM } }
};

SpToolGroup sp_tool_group_id(SpTool tool)
{
    uint32_t g, m;
    for (g = 0u; g < (uint32_t)SP_TGROUP_COUNT; ++g) {
        for (m = 0u; m < kToolGroups[g].count; ++m) {
            if (kToolGroups[g].members[m] == tool) {
                return (SpToolGroup)g;
            }
        }
    }
    return SP_TGROUP_MOVE;
}

SpTool sp_tool_group_first(SpToolGroup group)
{
    if ((uint32_t)group >= (uint32_t)SP_TGROUP_COUNT) return SP_TOOL_MOVE;
    return kToolGroups[group].members[0];
}

uint32_t sp_tool_group_member_count(SpToolGroup group)
{
    if ((uint32_t)group >= (uint32_t)SP_TGROUP_COUNT) return 0u;
    return kToolGroups[group].count;
}

SpTool sp_tool_group_member(SpToolGroup group, uint32_t index)
{
    if ((uint32_t)group >= (uint32_t)SP_TGROUP_COUNT ||
        index >= kToolGroups[group].count) {
        return SP_TOOL_MOVE;
    }
    return kToolGroups[group].members[index];
}

SpTool sp_tool_cycle_group(SpTool current)
{
    SpToolGroup g = sp_tool_group_id(current);
    uint32_t count = kToolGroups[g].count;
    uint32_t m;
    if (count <= 1u) return current;
    for (m = 0u; m < count; ++m) {
        if (kToolGroups[g].members[m] == current) {
            return kToolGroups[g].members[(m + 1u) % count];
        }
    }
    return kToolGroups[g].members[0];
}

const char *sp_tool_group_name(SpToolGroup group)
{
    if ((uint32_t)group >= (uint32_t)SP_TGROUP_COUNT) return "Unknown";
    return kToolGroups[group].name;
}

/* --- M7 right-dock 5 tabbed groups --- */

typedef struct {
    const char *title;
    uint32_t    tab_count;
    const char *tabs[3];
} SpDockGroupDef;

static const SpDockGroupDef kDockGroups[SP_DOCK_COUNT] = {
    { "Color / Swatches",                 2u, { "Color",      "Swatches",    NULL } },
    { "Properties / Adjustments / Brushes", 3u, { "Properties", "Adjustments", "Brushes" } },
    { "Layers / Channels / Paths",        3u, { "Layers",     "Channels",    "Paths" } },
    { "History / Actions",                2u, { "History",    "Actions",     NULL } },
    { "Navigator / Info / Histogram",     3u, { "Navigator",  "Info",        "Histogram" } }
};

uint32_t sp_dock_tab_count(SpDockGroup group)
{
    if ((uint32_t)group >= (uint32_t)SP_DOCK_COUNT) return 0u;
    return kDockGroups[group].tab_count;
}

const char *sp_dock_group_title(SpDockGroup group)
{
    if ((uint32_t)group >= (uint32_t)SP_DOCK_COUNT) return "";
    return kDockGroups[group].title;
}

const char *sp_dock_tab_label(SpDockGroup group, uint32_t tab_idx)
{
    if ((uint32_t)group >= (uint32_t)SP_DOCK_COUNT ||
        tab_idx >= kDockGroups[group].tab_count) {
        return "";
    }
    return kDockGroups[group].tabs[tab_idx];
}

int sp_state_set_dock_tab(SpAppState *st, SpDockGroup group, uint32_t tab_idx)
{
    if (!st || (uint32_t)group >= (uint32_t)SP_DOCK_COUNT ||
        tab_idx >= kDockGroups[group].tab_count) {
        return 0;
    }
    st->dock_active_tab[group] = (uint8_t)tab_idx;
    st->dock_group_open[group] = 1u;
    return 1;
}

int sp_state_toggle_dock_group(SpAppState *st, SpDockGroup group)
{
    if (!st || (uint32_t)group >= (uint32_t)SP_DOCK_COUNT) {
        return 0;
    }
    st->dock_group_open[group] = st->dock_group_open[group] ? 0u : 1u;
    if (group == SP_DOCK_COLOR)   st->color_palette_open = st->dock_group_open[group];
    if (group == SP_DOCK_LAYERS)  st->layers_palette_open = st->dock_group_open[group];
    if (group == SP_DOCK_HISTORY) st->history_palette_open = st->dock_group_open[group];
    if (group == SP_DOCK_NAV)     st->info_palette_open = st->dock_group_open[group];
    return 1;
}

/* --- M7 inline layer rename & drag-to-reorder state --- */

int sp_state_begin_layer_rename(SpAppState *st, uint32_t layer_index)
{
    if (!st || !st->doc_loaded || layer_index >= st->layer_count) {
        return 0;
    }
    st->rename_active = 1;
    st->rename_layer_idx = (int)layer_index;
    snprintf(st->rename_buf, sizeof(st->rename_buf), "%s", st->layers[layer_index].name);
    return 1;
}

int sp_state_commit_layer_rename(SpAppState *st, const char *new_name)
{
    int idx;
    if (!st || !st->rename_active) {
        return 0;
    }
    idx = st->rename_layer_idx;
    if (idx < 0 || (uint32_t)idx >= st->layer_count || !new_name || !new_name[0]) {
        sp_state_cancel_layer_rename(st);
        return 0;
    }
    push_undo(st);
    snprintf(st->layers[idx].name, sizeof(st->layers[idx].name), "%s", new_name);
    sp_state_cancel_layer_rename(st);
    st->doc_rev++;
    st->dirty = 1;
    return 1;
}

void sp_state_cancel_layer_rename(SpAppState *st)
{
    if (!st) {
        return;
    }
    st->rename_active = 0;
    st->rename_layer_idx = -1;
    st->rename_buf[0] = '\0';
}

int sp_state_begin_layer_drag(SpAppState *st, uint32_t src_layer_index)
{
    if (!st || !st->doc_loaded || st->layer_count <= 1u || src_layer_index >= st->layer_count) {
        return 0;
    }
    st->drag_src_layer = (int)src_layer_index;
    st->drag_target_idx = (int)src_layer_index;
    return 1;
}

int sp_state_update_layer_drag(SpAppState *st, int target_idx)
{
    if (!st || st->drag_src_layer < 0 || st->layer_count == 0u) {
        return 0;
    }
    st->drag_target_idx = clamp_int(target_idx, 0, (int)st->layer_count - 1);
    return 1;
}

int sp_state_commit_layer_drag(SpAppState *st)
{
    int src, dst;
    SpLayer moved;
    if (!st || st->drag_src_layer < 0 || st->drag_target_idx < 0 ||
        st->layer_count <= 1u) {
        sp_state_cancel_layer_drag(st);
        return 0;
    }
    src = st->drag_src_layer;
    dst = st->drag_target_idx;
    sp_state_cancel_layer_drag(st);
    if (src == dst || (uint32_t)src >= st->layer_count || (uint32_t)dst >= st->layer_count) {
        return 0;
    }
    push_undo(st);
    moved = st->layers[src];
    if (src < dst) {
        memmove(&st->layers[src], &st->layers[src + 1],
                (size_t)(dst - src) * sizeof(SpLayer));
    } else {
        memmove(&st->layers[dst + 1], &st->layers[dst],
                (size_t)(src - dst) * sizeof(SpLayer));
    }
    st->layers[dst] = moved;
    st->selected_layer = (uint32_t)dst;
    st->doc_rev++;
    st->dirty = 1;
    st->info_gen++;
    st->info_dirty = 1;
    return 1;
}

void sp_state_cancel_layer_drag(SpAppState *st)
{
    if (!st) {
        return;
    }
    st->drag_src_layer = -1;
    st->drag_target_idx = -1;
}

/* --- M7 bounded thumbnail cache metadata & GWorld budget math --- */

static uint32_t thumb_cache_recompute_bytes(const SpThumbCacheMeta *tc)
{
    uint32_t total = 0u;
    uint32_t i;
    for (i = 0u; i < SP_THUMB_LAYER_MAX_SLOTS; ++i) {
        if (tc->layers[i].valid) {
            total += sp_thumb_bytes_for_dims(tc->layers[i].width, tc->layers[i].height);
        }
    }
    if (tc->minimap_valid) {
        total += sp_thumb_bytes_for_dims(tc->minimap_w, tc->minimap_h);
    }
    return total;
}

uint32_t sp_thumb_bytes_for_dims(uint32_t w, uint32_t h)
{
    return w * h * SP_THUMB_BPP;
}

void sp_thumb_cache_init(SpThumbCacheMeta *tc, uint32_t doc_gw_bytes)
{
    if (!tc) {
        return;
    }
    memset(tc, 0, sizeof(*tc));
    tc->doc_gw_bytes = doc_gw_bytes;
    tc->budget_bytes = SP_GWORLD_BUDGET_BYTES;
}

void sp_thumb_cache_invalidate_all(SpThumbCacheMeta *tc)
{
    uint32_t i;
    if (!tc) {
        return;
    }
    for (i = 0u; i < SP_THUMB_LAYER_MAX_SLOTS; ++i) {
        tc->layers[i].dirty = 1u;
    }
    tc->minimap_dirty = 1u;
}

int sp_thumb_cache_set_layer(SpThumbCacheMeta *tc, uint32_t slot,
                             uint64_t layer_id, uint32_t doc_rev,
                             uint32_t w, uint32_t h)
{
    uint32_t old_bytes, new_bytes, projected;
    if (!tc || slot >= SP_THUMB_LAYER_MAX_SLOTS || w == 0u || h == 0u) {
        return 0;
    }
    if (w > SP_THUMB_LAYER_MAX_DIM || h > SP_THUMB_LAYER_MAX_DIM) {
        return 0;
    }
    old_bytes = tc->layers[slot].valid
        ? sp_thumb_bytes_for_dims(tc->layers[slot].width, tc->layers[slot].height)
        : 0u;
    new_bytes = sp_thumb_bytes_for_dims(w, h);
    projected = tc->doc_gw_bytes + (tc->thumb_bytes - old_bytes) + new_bytes;
    if (projected > tc->budget_bytes) {
        return 0;
    }
    tc->layers[slot].layer_id = layer_id;
    tc->layers[slot].doc_rev = doc_rev;
    tc->layers[slot].width = (uint16_t)w;
    tc->layers[slot].height = (uint16_t)h;
    tc->layers[slot].valid = 1u;
    tc->layers[slot].dirty = 0u;
    tc->thumb_bytes = thumb_cache_recompute_bytes(tc);
    return 1;
}

int sp_thumb_cache_set_minimap(SpThumbCacheMeta *tc, uint32_t doc_rev,
                               uint32_t w, uint32_t h)
{
    uint32_t old_bytes, new_bytes, projected;
    if (!tc || w == 0u || h == 0u) {
        return 0;
    }
    if (w > SP_THUMB_MINIMAP_MAX_DIM || h > SP_THUMB_MINIMAP_MAX_DIM) {
        return 0;
    }
    old_bytes = tc->minimap_valid
        ? sp_thumb_bytes_for_dims(tc->minimap_w, tc->minimap_h)
        : 0u;
    new_bytes = sp_thumb_bytes_for_dims(w, h);
    projected = tc->doc_gw_bytes + (tc->thumb_bytes - old_bytes) + new_bytes;
    if (projected > tc->budget_bytes) {
        return 0;
    }
    tc->doc_minimap_rev = doc_rev;
    tc->minimap_w = (uint16_t)w;
    tc->minimap_h = (uint16_t)h;
    tc->minimap_valid = 1u;
    tc->minimap_dirty = 0u;
    tc->thumb_bytes = thumb_cache_recompute_bytes(tc);
    return 1;
}

uint32_t sp_thumb_cache_total_bytes(const SpThumbCacheMeta *tc)
{
    if (!tc) {
        return 0u;
    }
    return tc->doc_gw_bytes + tc->thumb_bytes;
}

int sp_thumb_cache_within_budget(const SpThumbCacheMeta *tc)
{
    if (!tc) {
        return 0;
    }
    return (tc->doc_gw_bytes + tc->thumb_bytes <= tc->budget_bytes) ? 1 : 0;
}

static int sp_ends_with_ci(const char *s, const char *suffix)
{
    size_t slen, suflen, i;
    if (!s || !suffix) return 0;
    slen = strlen(s);
    suflen = strlen(suffix);
    if (slen < suflen) return 0;
    for (i = 0; i < suflen; ++i) {
        char a = s[slen - suflen + i];
        char b = suffix[i];
        if (a >= 'A' && a <= 'Z') a = (char)(a - 'A' + 'a');
        if (b >= 'A' && b <= 'Z') b = (char)(b - 'A' + 'a');
        if (a != b) return 0;
    }
    return 1;
}

uint32_t sp_stream_kind_for_filename(const char *name)
{
    if (!name || !name[0]) return 0u;
    if (sp_ends_with_ci(name, ".pcraft")) return SP_STREAM_KIND_OPEN_PCRAFT;
    if (sp_ends_with_ci(name, ".png"))    return SP_STREAM_KIND_OPEN_PNG;
    if (sp_ends_with_ci(name, ".jpg") || sp_ends_with_ci(name, ".jpeg")) return SP_STREAM_KIND_OPEN_JPEG;
    if (sp_ends_with_ci(name, ".tif") || sp_ends_with_ci(name, ".tiff")) return SP_STREAM_KIND_OPEN_TIFF;
    if (sp_ends_with_ci(name, ".webp"))   return SP_STREAM_KIND_OPEN_WEBP;
    if (sp_ends_with_ci(name, ".gif"))    return SP_STREAM_KIND_OPEN_GIF;
    if (sp_ends_with_ci(name, ".bmp"))    return SP_STREAM_KIND_OPEN_BMP;
    if (sp_ends_with_ci(name, ".psd") || sp_ends_with_ci(name, ".psb")) return SP_STREAM_KIND_OPEN_PSD;
    return 0u;
}

#define SP_FOURCC(a, b, c, d) \
    (((uint32_t)(uint8_t)(a) << 24) | ((uint32_t)(uint8_t)(b) << 16) | \
     ((uint32_t)(uint8_t)(c) << 8)  | ((uint32_t)(uint8_t)(d)))

uint32_t sp_stream_kind_for_hfs_type(uint32_t ftype)
{
    switch (ftype) {
    case SP_FOURCC('P', 'C', 'r', 'f'): return SP_STREAM_KIND_OPEN_PCRAFT;
    case SP_FOURCC('8', 'B', 'P', 'S'): return SP_STREAM_KIND_OPEN_PSD;
    case SP_FOURCC('P', 'N', 'G', 'f'): return SP_STREAM_KIND_OPEN_PNG;
    case SP_FOURCC('J', 'P', 'E', 'G'): return SP_STREAM_KIND_OPEN_JPEG;
    case SP_FOURCC('T', 'I', 'F', 'F'): return SP_STREAM_KIND_OPEN_TIFF;
    case SP_FOURCC('G', 'I', 'F', 'f'): return SP_STREAM_KIND_OPEN_GIF;
    case SP_FOURCC('B', 'M', 'P', 'f'): return SP_STREAM_KIND_OPEN_BMP;
    case SP_FOURCC('W', 'E', 'B', 'P'): return SP_STREAM_KIND_OPEN_WEBP;
    default: return 0u;
    }
}

void sp_sync_broker_rev(uint32_t *io_broker_rev, uint32_t req_handle, uint32_t reply_d2)
{
    if (!io_broker_rev) return;
    if (req_handle == 0u) {
        *io_broker_rev = 0u;
    } else if (reply_d2 > 0u) {
        *io_broker_rev = reply_d2;
    }
}

int sp_layer_sibling_reorder_target(const SpAppState *st, int move_up, uint32_t *out_to_index)
{
    uint32_t sel, parent_start = 0u, parent_end, i;
    uint32_t sib_idx = 0u, sib_count = 0u;
    uint8_t sel_depth;
    if (!st || st->layer_count <= 1u || st->selected_layer >= st->layer_count) return 0;
    sel = st->selected_layer;
    sel_depth = st->layers[sel].depth;

    /* Find contiguous sibling span sharing the same parent group in DFS order. */
    if (sel_depth > 0u) {
        i = sel;
        while (i > 0u) {
            i--;
            if (st->layers[i].depth < sel_depth) {
                parent_start = i + 1u;
                break;
            }
        }
    }
    parent_end = st->layer_count;
    for (i = sel + 1u; i < st->layer_count; ++i) {
        if (st->layers[i].depth < sel_depth) {
            parent_end = i;
            break;
        }
    }
    for (i = parent_start; i < parent_end; ++i) {
        if (st->layers[i].depth == sel_depth) {
            if (i == sel) sib_idx = sib_count;
            sib_count++;
        }
    }
    if (sib_count <= 1u) return 0;
    if (move_up) {
        if (sib_idx + 1u >= sib_count) return 0;
        if (out_to_index) *out_to_index = sib_idx + 1u;
        return 1;
    } else {
        if (sib_idx == 0u) return 0;
        if (out_to_index) *out_to_index = sib_idx - 1u;
        return 1;
    }
}

int sp_exec_cmd_needs_inspect(const char *cmd_id)
{
    if (!cmd_id || !cmd_id[0]) return 0;
    if (strcmp(cmd_id, "preview.set") == 0 ||
        strcmp(cmd_id, "preview.clear") == 0 ||
        strcmp(cmd_id, "document.histogram") == 0 ||
        strcmp(cmd_id, "color.sample") == 0 ||
        strcmp(cmd_id, "view.setScale") == 0 ||
        strcmp(cmd_id, "path.set") == 0 ||
        strcmp(cmd_id, "action.recordStart") == 0 ||
        strcmp(cmd_id, "action.recordStop") == 0 ||
        strcmp(cmd_id, "action.list") == 0) {
        return 0;
    }
    return 1;
}

int sp_exec_json_needs_inspect(const char *json, size_t len)
{
    SpJsonCur c;
    char key[24];
    char cmd[64];
    if (!json || len == 0u) return 0;
    c.p = json;
    c.end = json + len;
    if (!json_expect(&c, '{')) return 1;
    json_skip_ws(&c);
    if (c.p < c.end && *c.p == '}') return 0;
    for (;;) {
        if (!json_parse_string(&c, key, sizeof(key)) || !json_expect(&c, ':')) {
            return 1;
        }
        if (strcmp(key, "cmd") == 0) {
            if (!json_parse_string(&c, cmd, sizeof(cmd))) return 1;
            return sp_exec_cmd_needs_inspect(cmd);
        }
        if (!json_skip_value(&c, 1)) return 1;
        json_skip_ws(&c);
        if (c.p < c.end && *c.p == ',') {
            c.p++;
            continue;
        }
        break;
    }
    return 1;
}

int sp_layer_is_non_raster(const SpLayer *ly)
{
    if (!ly) return 0;
    return (ly->is_group || ly->is_text || ly->is_adjustment || ly->is_shape) ? 1 : 0;
}

int sp_state_can_submit_stroke(const SpAppState *st, int is_engine_doc, int engine_ready)
{
    if (!st || !st->doc_loaded || st->in_modal || st->pending_op != SP_PEND_NONE) return 0;
    if (st->active_tool != SP_TOOL_BRUSH && st->active_tool != SP_TOOL_ERASER) return 0;
    if (st->selected_layer >= st->layer_count) return 0;
    if (is_engine_doc) {
        if (!engine_ready) return 0;
        if (sp_layer_is_non_raster(&st->layers[st->selected_layer])) {
            return 0;
        }
    }
    return 1;
}

const char *sp_gradient_shape_name(int shape_idx)
{
    static const char *const kShapes[5] = {
        "linear", "radial", "angle", "reflected", "diamond"
    };
    if (shape_idx < 0 || shape_idx > 4) return "linear";
    return kShapes[shape_idx];
}

static int fmt_signed_i32(char buf[24], int v)
{
    char ubuf[24];
    uint64_t mag;
    size_t ulen;
    if (v < 0) {
        mag = (uint64_t)(-(int64_t)v);
        ulen = sp_fmt_u64(ubuf, mag);
        if (ulen + 2u > 24u) return 0;
        buf[0] = '-';
        memcpy(buf + 1, ubuf, ulen + 1u);
        return (int)(ulen + 1u);
    }
    return (int)sp_fmt_u64(buf, (uint64_t)v);
}

int sp_wire_fmt_gradient_for_layer(char *out, size_t cap, uint64_t layer_id,
                                   int fx, int fy, int tx, int ty,
                                   const uint8_t start_rgba[4], const uint8_t end_rgba[4],
                                   int shape, int reverse, int opacity_pct)
{
    char sbuf[4][24], ebuf[4][24], obuf[24];
    char fxb[24], fyb[24], txb[24], tyb[24], idb[24];
    int k, n;
    int op = clamp_int(opacity_pct, 1, 100);
    if (!out || cap < 128u || !start_rgba || !end_rgba) return -1;
    for (k = 0; k < 4; ++k) {
        sp_fmt_fixed(sbuf[k], (double)start_rgba[k] / 255.0, 3);
        sp_fmt_fixed(ebuf[k], (double)end_rgba[k] / 255.0, 3);
    }
    sp_fmt_fixed(obuf, (double)op / 100.0, 2);
    fmt_signed_i32(fxb, fx);
    fmt_signed_i32(fyb, fy);
    fmt_signed_i32(txb, tx);
    fmt_signed_i32(tyb, ty);
    if (layer_id > 0u) {
        sp_fmt_u64(idb, layer_id);
        n = snprintf(out, cap,
                     "{\"cmd\":\"paint.gradient\",\"params\":{"
                     "\"layer_id\":%s,"
                     "\"from\":[%s,%s],\"to\":[%s,%s],"
                     "\"start_color\":[%s,%s,%s,%s],"
                     "\"end_color\":[%s,%s,%s,%s],"
                     "\"shape\":\"%s\",\"reverse\":%s,\"opacity\":%s}}",
                     idb, fxb, fyb, txb, tyb,
                     sbuf[0], sbuf[1], sbuf[2], sbuf[3],
                     ebuf[0], ebuf[1], ebuf[2], ebuf[3],
                     sp_gradient_shape_name(shape),
                     reverse ? "true" : "false",
                     obuf);
    } else {
        n = snprintf(out, cap,
                     "{\"cmd\":\"paint.gradient\",\"params\":{"
                     "\"from\":[%s,%s],\"to\":[%s,%s],"
                     "\"start_color\":[%s,%s,%s,%s],"
                     "\"end_color\":[%s,%s,%s,%s],"
                     "\"shape\":\"%s\",\"reverse\":%s,\"opacity\":%s}}",
                     fxb, fyb, txb, tyb,
                     sbuf[0], sbuf[1], sbuf[2], sbuf[3],
                     ebuf[0], ebuf[1], ebuf[2], ebuf[3],
                     sp_gradient_shape_name(shape),
                     reverse ? "true" : "false",
                     obuf);
    }
    return (n > 0 && (size_t)n < cap) ? n : -1;
}

int sp_wire_fmt_gradient(char *out, size_t cap, int fx, int fy, int tx, int ty,
                         const uint8_t start_rgba[4], const uint8_t end_rgba[4],
                         int shape, int reverse, int opacity_pct)
{
    return sp_wire_fmt_gradient_for_layer(out, cap, 0u, fx, fy, tx, ty,
                                          start_rgba, end_rgba,
                                          shape, reverse, opacity_pct);
}

int sp_wire_fmt_paint_fill_for_layer(char *out, size_t cap, int x, int y,
                                     const uint8_t rgba[4], int tolerance,
                                     int contiguous, int opacity_pct,
                                     uint64_t layer_id)
{
    char cbuf[4][24], xb[24], yb[24], tb[24], ob[24], idb[24];
    int k, n;
    int tol = clamp_int(tolerance, 0, 255);
    int op = clamp_int(opacity_pct, 1, 100);
    if (!out || cap < 96u || !rgba) return -1;
    for (k = 0; k < 4; ++k) {
        sp_fmt_fixed(cbuf[k], (double)rgba[k] / 255.0, 3);
    }
    sp_fmt_u64(xb, (uint64_t)(x > 0 ? x : 0));
    sp_fmt_u64(yb, (uint64_t)(y > 0 ? y : 0));
    sp_fmt_u64(tb, (uint64_t)tol);
    sp_fmt_fixed(ob, (double)op / 100.0, 2);
    if (layer_id != 0u) {
        sp_fmt_u64(idb, layer_id);
        n = snprintf(out, cap,
                     "{\"cmd\":\"paint.fill\",\"params\":{"
                     "\"layer_id\":%s,"
                     "\"x\":%s,\"y\":%s,\"tolerance\":%s,\"contiguous\":%s,"
                     "\"anti_alias\":true,\"opacity\":%s,\"color\":[%s,%s,%s,%s]}}",
                     idb, xb, yb, tb, contiguous ? "true" : "false", ob,
                     cbuf[0], cbuf[1], cbuf[2], cbuf[3]);
    } else {
        n = snprintf(out, cap,
                     "{\"cmd\":\"paint.fill\",\"params\":{"
                     "\"x\":%s,\"y\":%s,\"tolerance\":%s,\"contiguous\":%s,"
                     "\"anti_alias\":true,\"opacity\":%s,\"color\":[%s,%s,%s,%s]}}",
                     xb, yb, tb, contiguous ? "true" : "false", ob,
                     cbuf[0], cbuf[1], cbuf[2], cbuf[3]);
    }
    return (n > 0 && (size_t)n < cap) ? n : -1;
}

int sp_wire_fmt_paint_fill(char *out, size_t cap, int x, int y,
                           const uint8_t rgba[4], int tolerance,
                           int contiguous, int opacity_pct)
{
    return sp_wire_fmt_paint_fill_for_layer(out, cap, x, y, rgba, tolerance,
                                            contiguous, opacity_pct, 0u);
}

int sp_wire_fmt_layer_translate(char *out, size_t cap, int dx, int dy, uint64_t layer_id)
{
    char dxb[24], dyb[24], idb[24];
    int n;
    if (!out || cap < 64u) return -1;
    fmt_signed_i32(dxb, dx);
    fmt_signed_i32(dyb, dy);
    if (layer_id != 0u) {
        sp_fmt_u64(idb, layer_id);
        n = snprintf(out, cap,
                     "{\"cmd\":\"layer.translate\",\"params\":{"
                     "\"layer_id\":%s,\"dx\":%s,\"dy\":%s}}",
                     idb, dxb, dyb);
    } else {
        n = snprintf(out, cap,
                     "{\"cmd\":\"layer.translate\",\"params\":{"
                     "\"dx\":%s,\"dy\":%s}}",
                     dxb, dyb);
    }
    return (n > 0 && (size_t)n < cap) ? n : -1;
}

int sp_wire_fmt_color_sample(char *out, size_t cap, int x, int y)
{
    char xb[24], yb[24];
    int n;
    if (!out || cap < 48u) return -1;
    sp_fmt_u64(xb, (uint64_t)(x > 0 ? x : 0));
    sp_fmt_u64(yb, (uint64_t)(y > 0 ? y : 0));
    n = snprintf(out, cap,
                 "{\"cmd\":\"color.sample\",\"params\":{\"x\":%s,\"y\":%s}}",
                 xb, yb);
    return (n > 0 && (size_t)n < cap) ? n : -1;
}

int sp_wire_parse_color_sample(const char *json, size_t len,
                               uint8_t out_rgba[4], int *out_x, int *out_y)
{
    SpJsonCur c;
    char key[24];
    int got_rgba8 = 0;
    int sx = 0, sy = 0;
    uint8_t rgba[4] = {0, 0, 0, 255};
    if (!json || len == 0u || !out_rgba) return 0;
    c.p = json;
    c.end = json + len;
    if (!json_expect(&c, '{')) return 0;
    json_skip_ws(&c);
    if (c.p < c.end && *c.p == '}') return 0;
    for (;;) {
        if (!json_parse_string(&c, key, sizeof(key)) || !json_expect(&c, ':')) return 0;
        if (strcmp(key, "rgba8") == 0) {
            int i;
            if (!json_expect(&c, '[')) return 0;
            for (i = 0; i < 4; ++i) {
                uint64_t v = 0;
                if (!json_parse_u64(&c, &v)) return 0;
                if (v > 255u) v = 255u;
                rgba[i] = (uint8_t)v;
                if (i < 3 && !json_expect(&c, ',')) return 0;
            }
            if (!json_expect(&c, ']')) return 0;
            got_rgba8 = 1;
        } else if (strcmp(key, "x") == 0) {
            uint64_t v = 0;
            if (!json_parse_u64(&c, &v)) return 0;
            sx = (int)v;
        } else if (strcmp(key, "y") == 0) {
            uint64_t v = 0;
            if (!json_parse_u64(&c, &v)) return 0;
            sy = (int)v;
        } else {
            if (!json_skip_value(&c, 1)) return 0;
        }
        json_skip_ws(&c);
        if (c.p < c.end && *c.p == ',') { c.p++; continue; }
        break;
    }
    if (!json_expect(&c, '}') || !got_rgba8) return 0;
    memcpy(out_rgba, rgba, 4);
    if (out_x) *out_x = sx;
    if (out_y) *out_y = sy;
    return 1;
}

int sp_state_map_shortcut_key(const SpAppState *st, int ch,
                              int cmd_held, int textedit_active)
{
    if (cmd_held || textedit_active) return 0;
    if (st && (st->in_modal || st->modal_depth > 0)) return 0;
    switch (ch) {
    case 'v': case 'V': return SP_CMD_TOOL_MOVE;
    case 'm': case 'M':
        if (st && st->active_tool == SP_TOOL_MARQUEE_RECT) return SP_CMD_TOOL_MARQUEE_ELL;
        return SP_CMD_TOOL_MARQUEE_RECT;
    case 'l': case 'L': return SP_CMD_TOOL_LASSO;
    case 'w': case 'W': return SP_CMD_TOOL_MAGIC_WAND;
    case 'c': case 'C': return SP_CMD_TOOL_CROP;
    case 'b': case 'B': return SP_CMD_TOOL_BRUSH;
    case 'e': case 'E': return SP_CMD_TOOL_ERASER;
    case 'g': case 'G':
        if (st && st->active_tool == SP_TOOL_BUCKET) return SP_CMD_TOOL_GRADIENT;
        return SP_CMD_TOOL_BUCKET;
    case 'i': case 'I': return SP_CMD_TOOL_EYEDROPPER;
    case 't': case 'T': return SP_CMD_TOOL_TYPE;
    case 'h': case 'H': return SP_CMD_TOOL_HAND;
    case 'z': case 'Z': return SP_CMD_TOOL_ZOOM;
    case 'x': case 'X': return SP_CMD_SWAP_COLORS;
    case 'd': case 'D': return SP_CMD_RESET_COLORS;
    case '[': return SP_CMD_BRUSH_SMALLER;
    case ']': return SP_CMD_BRUSH_LARGER;
    case '1': return SP_CMD_OPACITY_10;
    case '2': return SP_CMD_OPACITY_20;
    case '3': return SP_CMD_OPACITY_30;
    case '4': return SP_CMD_OPACITY_40;
    case '5': return SP_CMD_OPACITY_50;
    case '6': return SP_CMD_OPACITY_60;
    case '7': return SP_CMD_OPACITY_70;
    case '8': return SP_CMD_OPACITY_80;
    case '9': return SP_CMD_OPACITY_90;
    case '0': return SP_CMD_OPACITY_100;
    default:  return 0;
    }
}

/* --- M8 state helpers --- */

void sp_state_reset_transform(SpAppState *st)
{
    if (!st) {
        return;
    }
    st->transform_active = 0;
    st->tx_sx_pct = 100;
    st->tx_sy_pct = 100;
    st->tx_angle_tenth_deg = 0;
    st->tx_dx = 0;
    st->tx_dy = 0;
    st->tx_flip_h = 0;
    st->tx_flip_v = 0;
}

void sp_state_poly_reset(SpAppState *st)
{
    if (!st) {
        return;
    }
    st->poly_pt_count = 0u;
}

int sp_state_poly_add(SpAppState *st, int x, int y)
{
    if (!st || st->poly_pt_count >= SP_MAX_POLY_LASSO_PTS) {
        return 0;
    }
    st->poly_pts[st->poly_pt_count][0] = (int32_t)x;
    st->poly_pts[st->poly_pt_count][1] = (int32_t)y;
    st->poly_pt_count++;
    return 1;
}

uint32_t sp_state_poly_count(const SpAppState *st)
{
    return st ? st->poly_pt_count : 0u;
}

const char *sp_retouch_range_name(int range)
{
    switch (range) {
    case 0:  return "shadows";
    case 2:  return "highlights";
    default: return "midtones";
    }
}

const char *sp_sponge_mode_name(int mode)
{
    return (mode == 1) ? "saturate" : "desaturate";
}

void sp_paint_stroke_opts_from_state(const SpAppState *st, uint64_t layer_id,
                                     SpPaintStrokeOpts *out)
{
    if (!out) {
        return;
    }
    memset(out, 0, sizeof(*out));
    out->layer_id = layer_id;
    out->brush_size = SP_BRUSH_DEFAULT;
    out->hardness_pct = 80;
    out->opacity_pct = 100;
    out->flow_pct = 100;
    out->strength_pct = 50;
    out->range = 1;
    out->sponge_mode = 0;
    out->aligned = 1;
    out->tolerance_pct = 30;
    out->contiguous = 1;
    out->anti_alias = 1;
    out->color[3] = 255;
    out->fg_rgba[3] = 255;
    out->bg_rgba[0] = 255;
    out->bg_rgba[1] = 255;
    out->bg_rgba[2] = 255;
    out->bg_rgba[3] = 255;
    if (!st) {
        return;
    }
    out->brush_size = clamp_int(st->brush_size, SP_BRUSH_MIN, 500);
    out->hardness_pct = clamp_int(st->brush_hardness, 0, 100);
    out->opacity_pct = clamp_int(st->brush_opacity, 0, 100);
    out->flow_pct = clamp_int(st->brush_flow, 0, 100);
    out->strength_pct = clamp_int(st->retouch_strength, 1, 100);
    out->range = clamp_int(st->retouch_range, 0, 2);
    out->sponge_mode = st->sponge_mode ? 1 : 0;
    out->has_source = st->clone_src_set ? 1 : 0;
    out->source_x = st->clone_src_x;
    out->source_y = st->clone_src_y;
    out->aligned = st->clone_aligned ? 1 : 0;
    out->tolerance_pct = clamp_int((st->wand_tolerance * 100 + 127) / 255, 0, 100);
    out->contiguous = st->wand_contiguous ? 1 : 0;
    memcpy(out->color, st->fg_rgba, 4);
    memcpy(out->fg_rgba, st->fg_rgba, 4);
    memcpy(out->bg_rgba, st->bg_rgba, 4);
}

/* --- M8 Retro68-safe JSON wire encoders matching m6.rs verbatim --- */

static double clamp_double(double v, double lo, double hi)
{
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static int valid_transform_scale(double s)
{
    /* Match m6.rs parse_transform_params: reject NaN/Inf, |s| < 0.01, |s| > 100.0. */
    if (!(s >= -100.0 && s <= 100.0)) return 0;
    if (s > -0.01 && s < 0.01) return 0;
    return 1;
}

static int fmt_rgba_unit(char out_buf[4][24], const uint8_t rgba[4])
{
    int k;
    for (k = 0; k < 4; ++k) {
        sp_fmt_fixed(out_buf[k], (double)rgba[k] / 255.0, 3);
    }
    return 1;
}

static int fmt_transform_common(char *out, size_t cap, const char *cmd,
                                uint64_t layer_id,
                                double sx, double sy,
                                double angle_deg, double skew_x, double skew_y,
                                double dx, double dy, int flip_h, int flip_v)
{
    char idb[24], sxb[24], syb[24], angb[24], skxb[24], skyb[24], dxb[24], dyb[24];
    int n;
    if (!out || cap == 0u || !cmd) {
        return -1;
    }
    if (!valid_transform_scale(sx) || !valid_transform_scale(sy)) {
        return -1;
    }
    if (!(angle_deg >= -36000.0 && angle_deg <= 36000.0) ||
        !(skew_x >= -360.0 && skew_x <= 360.0) ||
        !(skew_y >= -360.0 && skew_y <= 360.0) ||
        !(dx >= -65536.0 && dx <= 65536.0) ||
        !(dy >= -65536.0 && dy <= 65536.0)) {
        return -1;
    }
    sp_fmt_fixed(sxb, sx, 3);
    sp_fmt_fixed(syb, sy, 3);
    sp_fmt_fixed(angb, clamp_double(angle_deg, -3600.0, 3600.0), 2);
    sp_fmt_fixed(skxb, clamp_double(skew_x, -85.0, 85.0), 2);
    sp_fmt_fixed(skyb, clamp_double(skew_y, -85.0, 85.0), 2);
    sp_fmt_fixed(dxb, clamp_double(dx, -16384.0, 16384.0), 2);
    sp_fmt_fixed(dyb, clamp_double(dy, -16384.0, 16384.0), 2);
    if (layer_id != 0u) {
        sp_fmt_u64(idb, layer_id);
        n = snprintf(out, cap,
                     "{\"cmd\":\"%s\",\"params\":{"
                     "\"layer_id\":%s,"
                     "\"sx\":%s,\"sy\":%s,\"angle_deg\":%s,"
                     "\"skew_x\":%s,\"skew_y\":%s,"
                     "\"dx\":%s,\"dy\":%s,"
                     "\"flip_h\":%s,\"flip_v\":%s}}",
                     cmd, idb, sxb, syb, angb, skxb, skyb, dxb, dyb,
                     flip_h ? "true" : "false",
                     flip_v ? "true" : "false");
    } else {
        n = snprintf(out, cap,
                     "{\"cmd\":\"%s\",\"params\":{"
                     "\"sx\":%s,\"sy\":%s,\"angle_deg\":%s,"
                     "\"skew_x\":%s,\"skew_y\":%s,"
                     "\"dx\":%s,\"dy\":%s,"
                     "\"flip_h\":%s,\"flip_v\":%s}}",
                     cmd, sxb, syb, angb, skxb, skyb, dxb, dyb,
                     flip_h ? "true" : "false",
                     flip_v ? "true" : "false");
    }
    return (n > 0 && (size_t)n < cap) ? n : -1;
}

int sp_wire_fmt_transform_begin(char *out, size_t cap, uint64_t layer_id)
{
    char idb[24];
    int n;
    if (!out || cap == 0u) {
        return -1;
    }
    if (layer_id != 0u) {
        sp_fmt_u64(idb, layer_id);
        n = snprintf(out, cap,
                     "{\"cmd\":\"transform.begin\",\"params\":{\"layer_id\":%s}}",
                     idb);
    } else {
        n = snprintf(out, cap, "{\"cmd\":\"transform.begin\",\"params\":{}}");
    }
    return (n > 0 && (size_t)n < cap) ? n : -1;
}

int sp_wire_fmt_transform_preview(char *out, size_t cap,
                                  double sx, double sy,
                                  double angle_deg, double skew_x, double skew_y,
                                  double dx, double dy, int flip_h, int flip_v)
{
    return fmt_transform_common(out, cap, "transform.preview", 0u,
                                sx, sy, angle_deg, skew_x, skew_y,
                                dx, dy, flip_h, flip_v);
}

int sp_wire_fmt_transform_commit(char *out, size_t cap)
{
    int n;
    if (!out || cap == 0u) {
        return -1;
    }
    n = snprintf(out, cap, "{\"cmd\":\"transform.commit\",\"params\":{}}");
    return (n > 0 && (size_t)n < cap) ? n : -1;
}

int sp_wire_fmt_transform_cancel(char *out, size_t cap)
{
    int n;
    if (!out || cap == 0u) {
        return -1;
    }
    n = snprintf(out, cap, "{\"cmd\":\"transform.cancel\",\"params\":{}}");
    return (n > 0 && (size_t)n < cap) ? n : -1;
}

int sp_wire_fmt_transform_apply(char *out, size_t cap, uint64_t layer_id,
                                double sx, double sy,
                                double angle_deg, double skew_x, double skew_y,
                                double dx, double dy, int flip_h, int flip_v)
{
    return fmt_transform_common(out, cap, "transform.apply", layer_id,
                                sx, sy, angle_deg, skew_x, skew_y,
                                dx, dy, flip_h, flip_v);
}

int sp_wire_fmt_edit_fill(char *out, size_t cap, uint64_t layer_id,
                          const uint8_t rgba[4], int opacity_pct)
{
    char cbuf[4][24], obuf[24], idb[24];
    int op = clamp_int(opacity_pct, 0, 100);
    int n;
    if (!out || cap == 0u || !rgba) {
        return -1;
    }
    fmt_rgba_unit(cbuf, rgba);
    sp_fmt_fixed(obuf, (double)op / 100.0, 2);
    if (layer_id != 0u) {
        sp_fmt_u64(idb, layer_id);
        n = snprintf(out, cap,
                     "{\"cmd\":\"edit.fill\",\"params\":{"
                     "\"layer_id\":%s,"
                     "\"color\":[%s,%s,%s,%s],\"opacity\":%s}}",
                     idb, cbuf[0], cbuf[1], cbuf[2], cbuf[3], obuf);
    } else {
        n = snprintf(out, cap,
                     "{\"cmd\":\"edit.fill\",\"params\":{"
                     "\"color\":[%s,%s,%s,%s],\"opacity\":%s}}",
                     cbuf[0], cbuf[1], cbuf[2], cbuf[3], obuf);
    }
    return (n > 0 && (size_t)n < cap) ? n : -1;
}

int sp_wire_fmt_edit_stroke(char *out, size_t cap, uint64_t layer_id,
                            int width, const uint8_t rgba[4],
                            const char *position, int opacity_pct)
{
    char cbuf[4][24], obuf[24], idb[24];
    const char *pos_str = (position && position[0]) ? position : "center";
    int w = clamp_int(width, 1, 250);
    int op = clamp_int(opacity_pct, 0, 100);
    int n;
    if (!out || cap == 0u || !rgba) {
        return -1;
    }
    if (strcmp(pos_str, "inside") != 0 &&
        strcmp(pos_str, "center") != 0 &&
        strcmp(pos_str, "outside") != 0) {
        return -1;
    }
    fmt_rgba_unit(cbuf, rgba);
    sp_fmt_fixed(obuf, (double)op / 100.0, 2);
    if (layer_id != 0u) {
        sp_fmt_u64(idb, layer_id);
        n = snprintf(out, cap,
                     "{\"cmd\":\"edit.stroke\",\"params\":{"
                     "\"layer_id\":%s,"
                     "\"width\":%d.0,\"color\":[%s,%s,%s,%s],"
                     "\"position\":\"%s\",\"opacity\":%s}}",
                     idb, w, cbuf[0], cbuf[1], cbuf[2], cbuf[3], pos_str, obuf);
    } else {
        n = snprintf(out, cap,
                     "{\"cmd\":\"edit.stroke\",\"params\":{"
                     "\"width\":%d.0,\"color\":[%s,%s,%s,%s],"
                     "\"position\":\"%s\",\"opacity\":%s}}",
                     w, cbuf[0], cbuf[1], cbuf[2], cbuf[3], pos_str, obuf);
    }
    return (n > 0 && (size_t)n < cap) ? n : -1;
}

static int fmt_append_str(char *out, size_t cap, int *pos, const char *s)
{
    size_t rem;
    int n;
    if (*pos < 0 || (size_t)*pos >= cap) return 0;
    rem = cap - (size_t)*pos;
    n = snprintf(out + *pos, rem, "%s", s);
    if (n < 0 || (size_t)n >= rem) return 0;
    *pos += n;
    return 1;
}

static int is_valid_sel_mode(const char *mode)
{
    return (strcmp(mode, "replace") == 0 ||
            strcmp(mode, "add") == 0 ||
            strcmp(mode, "subtract") == 0 ||
            strcmp(mode, "intersect") == 0);
}

int sp_wire_fmt_paint_tool_stroke(char *out, size_t cap, const char *cmd,
                                  const SpPaintStrokeOpts *opts,
                                  const float (*pts)[3], size_t point_count)
{
    char idb[24], hbuf[24], obuf[24], fbuf[24], sbuf[24];
    char cbuf[4][24], fgbuf[4][24], bgbuf[4][24];
    char sxbuf[24], sybuf[24], tbuf[24];
    int size, hard, op, flow, strength, tol;
    int pos = 0, n;
    size_t i;
    int is_pencil, is_clone, is_spot, is_heal, is_tone, is_sponge;
    int is_filter, is_smudge, is_bg_erase, is_col_replace;

    if (!out || cap == 0u || !cmd || !opts || !pts || point_count == 0u) {
        return -1;
    }
    is_pencil      = (strcmp(cmd, "paint.pencil") == 0);
    is_clone       = (strcmp(cmd, "paint.cloneStamp") == 0);
    is_spot        = (strcmp(cmd, "paint.spotHeal") == 0);
    is_heal        = (strcmp(cmd, "paint.heal") == 0);
    is_tone        = (strcmp(cmd, "paint.dodge") == 0 || strcmp(cmd, "paint.burn") == 0);
    is_sponge      = (strcmp(cmd, "paint.sponge") == 0);
    is_filter      = (strcmp(cmd, "paint.blurBrush") == 0 || strcmp(cmd, "paint.sharpenBrush") == 0);
    is_smudge      = (strcmp(cmd, "paint.smudge") == 0);
    is_bg_erase    = (strcmp(cmd, "paint.bgErase") == 0);
    is_col_replace = (strcmp(cmd, "paint.colorReplace") == 0);

    if (!is_pencil && !is_clone && !is_spot && !is_heal && !is_tone &&
        !is_sponge && !is_filter && !is_smudge && !is_bg_erase && !is_col_replace) {
        return -1;
    }
    if (is_clone && !opts->has_source) {
        return -1;
    }

    size     = clamp_int(opts->brush_size, 1, 500);
    hard     = clamp_int(opts->hardness_pct, 0, 100);
    op       = clamp_int(opts->opacity_pct, 0, 100);
    flow     = clamp_int(opts->flow_pct, 0, 100);
    strength = clamp_int(opts->strength_pct, 0, 100);
    tol      = clamp_int(opts->tolerance_pct, 0, 100);

    sp_fmt_fixed(hbuf, (double)hard / 100.0, 2);
    sp_fmt_fixed(obuf, (double)op / 100.0, 2);
    sp_fmt_fixed(fbuf, (double)flow / 100.0, 2);
    sp_fmt_fixed(sbuf, (double)strength / 100.0, 2);
    sp_fmt_fixed(tbuf, (double)tol / 100.0, 2);

    n = snprintf(out, cap, "{\"cmd\":\"%s\",\"params\":{", cmd);
    if (n <= 0 || (size_t)n >= cap) return -1;
    pos = n;

    if (opts->layer_id != 0u) {
        sp_fmt_u64(idb, opts->layer_id);
        n = snprintf(out + pos, cap - (size_t)pos, "\"layer_id\":%s,", idb);
        if (n <= 0 || (size_t)n >= cap - (size_t)pos) return -1;
        pos += n;
    }

    if (is_pencil) {
        fmt_rgba_unit(cbuf, opts->color);
        n = snprintf(out + pos, cap - (size_t)pos,
                     "\"color\":[%s,%s,%s,%s],\"square\":false,",
                     cbuf[0], cbuf[1], cbuf[2], cbuf[3]);
        if (n <= 0 || (size_t)n >= cap - (size_t)pos) return -1;
        pos += n;
    } else if (is_clone) {
        fmt_signed_i32(sxbuf, opts->source_x);
        fmt_signed_i32(sybuf, opts->source_y);
        n = snprintf(out + pos, cap - (size_t)pos,
                     "\"source_x\":%s.0,\"source_y\":%s.0,\"aligned\":%s,",
                     sxbuf, sybuf, opts->aligned ? "true" : "false");
        if (n <= 0 || (size_t)n >= cap - (size_t)pos) return -1;
        pos += n;
    } else if (is_heal && opts->has_source) {
        fmt_signed_i32(sxbuf, opts->source_x);
        fmt_signed_i32(sybuf, opts->source_y);
        n = snprintf(out + pos, cap - (size_t)pos,
                     "\"source_x\":%s.0,\"source_y\":%s.0,",
                     sxbuf, sybuf);
        if (n <= 0 || (size_t)n >= cap - (size_t)pos) return -1;
        pos += n;
    } else if (is_tone) {
        n = snprintf(out + pos, cap - (size_t)pos,
                     "\"range\":\"%s\",\"exposure\":%s,\"protect_tones\":true,",
                     sp_retouch_range_name(opts->range), sbuf);
        if (n <= 0 || (size_t)n >= cap - (size_t)pos) return -1;
        pos += n;
    } else if (is_sponge) {
        n = snprintf(out + pos, cap - (size_t)pos,
                     "\"mode\":\"%s\",\"vibrance\":true,",
                     sp_sponge_mode_name(opts->sponge_mode));
        if (n <= 0 || (size_t)n >= cap - (size_t)pos) return -1;
        pos += n;
    } else if (is_filter || is_smudge) {
        n = snprintf(out + pos, cap - (size_t)pos, "\"strength\":%s,", sbuf);
        if (n <= 0 || (size_t)n >= cap - (size_t)pos) return -1;
        pos += n;
    } else if (is_bg_erase) {
        fmt_rgba_unit(fgbuf, opts->fg_rgba);
        fmt_rgba_unit(bgbuf, opts->bg_rgba);
        n = snprintf(out + pos, cap - (size_t)pos,
                     "\"tolerance\":%s,\"sampling\":\"continuous\","
                     "\"limits\":\"%s\",\"protect_foreground\":%s,"
                     "\"foreground\":[%s,%s,%s,%s],"
                     "\"background\":[%s,%s,%s,%s],",
                     tbuf,
                     opts->contiguous ? "contiguous" : "discontiguous",
                     opts->protect_fg ? "true" : "false",
                     fgbuf[0], fgbuf[1], fgbuf[2], fgbuf[3],
                     bgbuf[0], bgbuf[1], bgbuf[2], bgbuf[3]);
        if (n <= 0 || (size_t)n >= cap - (size_t)pos) return -1;
        pos += n;
    } else if (is_col_replace) {
        fmt_rgba_unit(cbuf, opts->color);
        fmt_rgba_unit(bgbuf, opts->bg_rgba);
        n = snprintf(out + pos, cap - (size_t)pos,
                     "\"mode\":\"color\",\"sampling\":\"continuous\","
                     "\"limits\":\"%s\",\"tolerance\":%s,\"anti_alias\":%s,"
                     "\"color\":[%s,%s,%s,%s],"
                     "\"background\":[%s,%s,%s,%s],",
                     opts->contiguous ? "contiguous" : "discontiguous",
                     tbuf,
                     opts->anti_alias ? "true" : "false",
                     cbuf[0], cbuf[1], cbuf[2], cbuf[3],
                     bgbuf[0], bgbuf[1], bgbuf[2], bgbuf[3]);
        if (n <= 0 || (size_t)n >= cap - (size_t)pos) return -1;
        pos += n;
    }

    if (is_pencil) {
        n = snprintf(out + pos, cap - (size_t)pos,
                     "\"size\":%d.0,\"opacity\":%s,\"flow\":%s,\"points\":[",
                     size, obuf, fbuf);
    } else {
        n = snprintf(out + pos, cap - (size_t)pos,
                     "\"size\":%d.0,\"hardness\":%s,\"opacity\":%s,\"flow\":%s,\"points\":[",
                     size, hbuf, obuf, fbuf);
    }
    if (n <= 0 || (size_t)n >= cap - (size_t)pos) return -1;
    pos += n;

    for (i = 0; i < point_count; ++i) {
        char pbuf[3][24];
        sp_fmt_fixed(pbuf[0], (double)pts[i][0], 2);
        sp_fmt_fixed(pbuf[1], (double)pts[i][1], 2);
        sp_fmt_fixed(pbuf[2], clamp_double((double)pts[i][2], 0.0, 1.0), 2);
        n = snprintf(out + pos, cap - (size_t)pos, "%s[%s,%s,%s]",
                     (i > 0u) ? "," : "", pbuf[0], pbuf[1], pbuf[2]);
        if (n <= 0 || (size_t)n >= cap - (size_t)pos) return -1;
        pos += n;
    }
    if (!fmt_append_str(out, cap, &pos, "]}}")) {
        return -1;
    }
    return pos;
}

int sp_wire_fmt_paint_magic_erase(char *out, size_t cap, uint64_t layer_id,
                                  int x, int y, int tolerance,
                                  int contiguous, int anti_alias, int opacity_pct)
{
    char idb[24], xb[24], yb[24], tb[24], ob[24];
    int tol = clamp_int(tolerance, 0, 255);
    int op = clamp_int(opacity_pct, 0, 100);
    int n;
    if (!out || cap == 0u) {
        return -1;
    }
    fmt_signed_i32(xb, x);
    fmt_signed_i32(yb, y);
    sp_fmt_u64(tb, (uint64_t)tol);
    sp_fmt_fixed(ob, (double)op / 100.0, 2);
    if (layer_id != 0u) {
        sp_fmt_u64(idb, layer_id);
        n = snprintf(out, cap,
                     "{\"cmd\":\"paint.magicErase\",\"params\":{"
                     "\"layer_id\":%s,"
                     "\"x\":%s,\"y\":%s,\"tolerance\":%s.0,"
                     "\"contiguous\":%s,\"anti_alias\":%s,\"opacity\":%s}}",
                     idb, xb, yb, tb,
                     contiguous ? "true" : "false",
                     anti_alias ? "true" : "false",
                     ob);
    } else {
        n = snprintf(out, cap,
                     "{\"cmd\":\"paint.magicErase\",\"params\":{"
                     "\"x\":%s,\"y\":%s,\"tolerance\":%s.0,"
                     "\"contiguous\":%s,\"anti_alias\":%s,\"opacity\":%s}}",
                     xb, yb, tb,
                     contiguous ? "true" : "false",
                     anti_alias ? "true" : "false",
                     ob);
    }
    return (n > 0 && (size_t)n < cap) ? n : -1;
}

int sp_wire_fmt_select_single_row(char *out, size_t cap, int y, const char *mode)
{
    const char *m = (mode && mode[0]) ? mode : "replace";
    char yb[24];
    int n;
    if (!out || cap == 0u || !is_valid_sel_mode(m)) {
        return -1;
    }
    fmt_signed_i32(yb, y);
    n = snprintf(out, cap,
                 "{\"cmd\":\"select.singleRow\",\"params\":{\"y\":%s,\"mode\":\"%s\"}}",
                 yb, m);
    return (n > 0 && (size_t)n < cap) ? n : -1;
}

int sp_wire_fmt_select_single_col(char *out, size_t cap, int x, const char *mode)
{
    const char *m = (mode && mode[0]) ? mode : "replace";
    char xb[24];
    int n;
    if (!out || cap == 0u || !is_valid_sel_mode(m)) {
        return -1;
    }
    fmt_signed_i32(xb, x);
    n = snprintf(out, cap,
                 "{\"cmd\":\"select.singleCol\",\"params\":{\"x\":%s,\"mode\":\"%s\"}}",
                 xb, m);
    return (n > 0 && (size_t)n < cap) ? n : -1;
}

int sp_wire_fmt_select_quick(char *out, size_t cap, int size, const char *mode,
                             const float (*pts)[2], size_t point_count)
{
    const char *m = (mode && mode[0]) ? mode : "replace";
    int sz = clamp_int(size, 1, 500);
    int pos, n;
    size_t i;
    if (!out || cap == 0u || !pts || point_count == 0u || !is_valid_sel_mode(m)) {
        return -1;
    }
    n = snprintf(out, cap,
                 "{\"cmd\":\"select.quickSelect\",\"params\":{"
                 "\"size\":%d.0,\"mode\":\"%s\",\"points\":[",
                 sz, m);
    if (n <= 0 || (size_t)n >= cap) return -1;
    pos = n;
    for (i = 0; i < point_count; ++i) {
        char xb[24], yb[24];
        sp_fmt_fixed(xb, (double)pts[i][0], 2);
        sp_fmt_fixed(yb, (double)pts[i][1], 2);
        n = snprintf(out + pos, cap - (size_t)pos, "%s[%s,%s]",
                     (i > 0u) ? "," : "", xb, yb);
        if (n <= 0 || (size_t)n >= cap - (size_t)pos) return -1;
        pos += n;
    }
    if (!fmt_append_str(out, cap, &pos, "]}}")) {
        return -1;
    }
    return pos;
}

int sp_wire_fmt_guide_add(char *out, size_t cap, const char *axis, double pos)
{
    char pbuf[24];
    int n;
    if (!out || cap == 0u || !axis) {
        return -1;
    }
    if (strcmp(axis, "h") != 0 && strcmp(axis, "v") != 0) {
        return -1;
    }
    if (!(pos >= -65536.0 && pos <= 65536.0)) {
        return -1;
    }
    sp_fmt_fixed(pbuf, pos, 2);
    n = snprintf(out, cap,
                 "{\"cmd\":\"guide.add\",\"params\":{\"axis\":\"%s\",\"pos\":%s}}",
                 axis, pbuf);
    return (n > 0 && (size_t)n < cap) ? n : -1;
}

int sp_wire_fmt_guide_remove(char *out, size_t cap, const char *axis,
                             int index, double pos)
{
    char buf[24];
    int n;
    if (!out || cap == 0u || !axis) {
        return -1;
    }
    if (strcmp(axis, "h") != 0 && strcmp(axis, "v") != 0) {
        return -1;
    }
    if (index >= 0) {
        sp_fmt_u64(buf, (uint64_t)index);
        n = snprintf(out, cap,
                     "{\"cmd\":\"guide.remove\",\"params\":{\"axis\":\"%s\",\"index\":%s}}",
                     axis, buf);
    } else {
        if (!(pos >= -65536.0 && pos <= 65536.0)) {
            return -1;
        }
        sp_fmt_fixed(buf, pos, 2);
        n = snprintf(out, cap,
                     "{\"cmd\":\"guide.remove\",\"params\":{\"axis\":\"%s\",\"pos\":%s}}",
                     axis, buf);
    }
    return (n > 0 && (size_t)n < cap) ? n : -1;
}

int sp_wire_fmt_guide_clear(char *out, size_t cap)
{
    int n;
    if (!out || cap == 0u) {
        return -1;
    }
    n = snprintf(out, cap, "{\"cmd\":\"guide.clear\",\"params\":{}}");
    return (n > 0 && (size_t)n < cap) ? n : -1;
}

int sp_stroke_dirty_view_rect(const float (*pts)[3], size_t point_count,
                              int brush_size,
                              int scroll_x, int scroll_y, int zoom_pct,
                              int canvas_w, int canvas_h,
                              int *out_x0, int *out_y0,
                              int *out_x1, int *out_y1)
{
    double min_x = 0.0, max_x = 0.0, min_y = 0.0, max_y = 0.0;
    int have_pt = 0;
    int64_t pad, z, sx, sy, dx0, dy0, dx1, dy1, vx0, vy0, vx1, vy1;
    size_t i;

    if (!pts || point_count == 0u || canvas_w <= 0 || canvas_h <= 0) {
        return 0;
    }
    for (i = 0u; i < point_count; ++i) {
        double px = (double)pts[i][0];
        double py = (double)pts[i][1];
        if (!isfinite(px) || !isfinite(py)) {
            continue;
        }
        /* Clamp huge finite coordinates safely away from int64 overflow. */
        if (px < -1048576.0) px = -1048576.0;
        if (px > 1048576.0) px = 1048576.0;
        if (py < -1048576.0) py = -1048576.0;
        if (py > 1048576.0) py = 1048576.0;
        if (!have_pt) {
            min_x = max_x = px;
            min_y = max_y = py;
            have_pt = 1;
        } else {
            if (px < min_x) min_x = px;
            if (px > max_x) max_x = px;
            if (py < min_y) min_y = py;
            if (py > max_y) max_y = py;
        }
    }
    if (!have_pt) {
        return 0;
    }

    if (brush_size < 0) brush_size = 0;
    if (brush_size > 5000) brush_size = 5000;
    pad = ((int64_t)brush_size / 2) + 8;
    if (pad < 8) pad = 8;

    dx0 = (int64_t)floor(min_x) - pad;
    dy0 = (int64_t)floor(min_y) - pad;
    dx1 = (int64_t)ceil(max_x) + pad + 1;
    dy1 = (int64_t)ceil(max_y) + pad + 1;

    z = (zoom_pct <= 0) ? 100 : (zoom_pct > 3200 ? 3200 : (int64_t)zoom_pct);
    sx = (scroll_x > 0) ? (int64_t)scroll_x : 0;
    sy = (scroll_y > 0) ? (int64_t)scroll_y : 0;

    /* Match engine.rs render_surface scaling: vx = (dx - sx) * z / 100. */
    vx0 = ((dx0 - sx) * z) / 100 - 2;
    vy0 = ((dy0 - sy) * z) / 100 - 2;
    vx1 = ((dx1 - sx) * z + 99) / 100 + 2;
    vy1 = ((dy1 - sy) * z + 99) / 100 + 2;

    if (vx0 < 0) vx0 = 0;
    if (vy0 < 0) vy0 = 0;
    if (vx1 > (int64_t)canvas_w) vx1 = (int64_t)canvas_w;
    if (vy1 > (int64_t)canvas_h) vy1 = (int64_t)canvas_h;
    if (vx1 <= vx0 || vy1 <= vy0) {
        return 0;
    }

    if (out_x0) *out_x0 = (int)vx0;
    if (out_y0) *out_y0 = (int)vy0;
    if (out_x1) *out_x1 = (int)vx1;
    if (out_y1) *out_y1 = (int)vy1;
    return 1;
}

int sp_wire_fmt_grid_set(char *out, size_t cap, int enabled,
                         double step_x, double step_y, int subdivisions)
{
    char sxb[24], syb[24], subb[24];
    int sub = clamp_int(subdivisions, 1, 16);
    int n;
    if (!out || cap == 0u) {
        return -1;
    }
    if (!(step_x > 0.0 && step_x <= 4096.0) || !(step_y > 0.0 && step_y <= 4096.0)) {
        return -1;
    }
    sp_fmt_fixed(sxb, clamp_double(step_x, 1.0, 4096.0), 2);
    sp_fmt_fixed(syb, clamp_double(step_y, 1.0, 4096.0), 2);
    sp_fmt_u64(subb, (uint64_t)sub);
    n = snprintf(out, cap,
                 "{\"cmd\":\"grid.set\",\"params\":{"
                 "\"enabled\":%s,\"step_x\":%s,\"step_y\":%s,\"subdivisions\":%s}}",
                 enabled ? "true" : "false", sxb, syb, subb);
    return (n > 0 && (size_t)n < cap) ? n : -1;
}
