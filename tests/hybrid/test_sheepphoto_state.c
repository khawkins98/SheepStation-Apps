#include "sp_state.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static void test_modal_idle_pause(void)
{
    SpAppState st;
    sp_state_load_demo_doc(&st, "modal.pcraft", 512, 512);
    assert(sp_state_should_poll_idle(&st) == 1);
    assert(sp_state_command_enabled(&st, SP_CMD_OPACITY_73) == 1);

    sp_state_modal_enter(&st);
    assert(st.in_modal == 1);
    assert(sp_state_should_poll_idle(&st) == 0);
    assert(sp_state_command_enabled(&st, SP_CMD_OPACITY_73) == 0);

    sp_state_modal_enter(&st); /* nested dialog */
    sp_state_modal_exit(&st);
    assert(st.in_modal == 1);
    assert(sp_state_should_poll_idle(&st) == 0);

    sp_state_modal_exit(&st);
    assert(st.in_modal == 0);
    assert(sp_state_should_poll_idle(&st) == 1);
    assert(sp_state_command_enabled(&st, SP_CMD_OPACITY_73) == 1);

    /* Extra exit cannot underflow modal_depth. */
    sp_state_modal_exit(&st);
    assert(st.modal_depth == 0 && st.in_modal == 0);
}

static void run_primary_workflow(SpAppState *st)
{
    assert(sp_state_dispatch(st, SP_CMD_TOOL_BRUSH) == 1);
    assert(sp_state_dispatch(st, SP_CMD_BRUSH_LARGER) == 1);
    assert(sp_state_dispatch(st, SP_CMD_SELECT_LAYER_1 + 2) == 1);
    assert(sp_state_dispatch(st, SP_CMD_LAYER_TOGGLE_VIS) == 1);
    assert(sp_state_dispatch(st, SP_CMD_SELECT_LAYER_1) == 1);
    assert(sp_state_dispatch(st, SP_CMD_OPACITY_73) == 1);
    assert(sp_state_dispatch(st, SP_CMD_ZOOM_IN) == 1);
    assert(sp_state_dispatch(st, SP_CMD_UNDO) == 1);
    assert(sp_state_dispatch(st, SP_CMD_REDO) == 1);
}

static void test_closed_palette_menu_parity(void)
{
    SpAppState open_p, closed_p;
    sp_state_load_demo_doc(&open_p, "parity.pcraft", 512, 512);
    sp_state_load_demo_doc(&closed_p, "parity.pcraft", 512, 512);

    open_p.layers_palette_open = 1;
    open_p.tools_palette_open = 1;
    closed_p.layers_palette_open = 0;
    closed_p.tools_palette_open = 0;

    run_primary_workflow(&open_p);
    run_primary_workflow(&closed_p);

    assert(open_p.doc_rev == closed_p.doc_rev);
    assert(open_p.dirty == closed_p.dirty);
    assert(open_p.active_tool == closed_p.active_tool);
    assert(open_p.brush_size == closed_p.brush_size);
    assert(open_p.selected_layer == closed_p.selected_layer);
    assert(open_p.zoom_pct == closed_p.zoom_pct);
    assert(open_p.viewport_gen == closed_p.viewport_gen);
    assert(open_p.layers[0].opacity_pct == 73);
    assert(closed_p.layers[0].opacity_pct == 73);
    assert(open_p.layers[2].visible == 0);
    assert(closed_p.layers[2].visible == 0);
}

static void test_opacity_undo_redo_and_save_copy_dirty(void)
{
    SpAppState st;
    uint32_t saved_rev;
    uint32_t i;

    sp_state_load_demo_doc(&st, "rev.pcraft", 512, 512);
    assert(st.dirty == 0 && st.doc_rev == 1);

    assert(sp_state_dispatch(&st, SP_CMD_OPACITY_73) == 1);
    assert(st.layers[st.selected_layer].opacity_pct == 73);
    assert(st.doc_rev == 2 && st.dirty == 1 && st.undo_depth == 1 && st.redo_depth == 0);

    /* Save Copy for rev 2 keeps dirty == 1. */
    saved_rev = st.doc_rev;
    sp_state_note_save_copy_done(&st, saved_rev);
    assert(st.dirty == 1 && st.has_saved_copy == 1 && st.last_saved_copy_rev == 2);

    /* Undo / Redo transitions. */
    assert(sp_state_dispatch(&st, SP_CMD_UNDO) == 1);
    assert(st.layers[st.selected_layer].opacity_pct == 100 && st.doc_rev == 3 && st.redo_depth == 1);
    assert(sp_state_dispatch(&st, SP_CMD_REDO) == 1);
    assert(st.layers[st.selected_layer].opacity_pct == 73 && st.doc_rev == 4 && st.redo_depth == 0);

    /* New edit clears redo stack. */
    assert(sp_state_dispatch(&st, SP_CMD_UNDO) == 1);
    assert(st.redo_depth == 1);
    assert(sp_state_set_layer_opacity(&st, 0, 50) == 1);
    assert(st.redo_depth == 0);

    /* Undo stack capped at SP_MAX_UNDO_DEPTH (32). */
    for (i = 0; i < SP_MAX_UNDO_DEPTH + 10u; ++i) {
        assert(sp_state_set_layer_opacity(&st, 0, (int)(i % 100u)) == 1);
    }
    assert(st.undo_depth == SP_MAX_UNDO_DEPTH);

    /* Stale reply from earlier rev ignored (both SUBMIT and TILE_RENDER). */
    sp_state_begin_pending(&st, SP_PEND_SUBMIT, 42u, st.doc_rev - 2u, 100);
    assert(sp_state_command_enabled(&st, SP_CMD_CANCEL) == 1);
    assert(sp_state_command_enabled(&st, SP_CMD_UNDO) == 0);
    assert(sp_state_command_enabled(&st, SP_CMD_REDO) == 0);
    assert(sp_state_command_enabled(&st, SP_CMD_OPACITY_73) == 0);
    assert(sp_state_command_enabled(&st, SP_CMD_OPACITY_DEC10) == 0);
    assert(sp_state_command_enabled(&st, SP_CMD_LAYER_TOGGLE_VIS) == 0);
    assert(sp_state_command_enabled(&st, SP_CMD_SELECT_LAYER_1) == 0);
    assert(sp_state_command_enabled(&st, SP_CMD_OPEN) == 0);
    assert(sp_state_command_enabled(&st, SP_CMD_SAVE_COPY) == 0);
    assert(sp_state_command_enabled(&st, SP_CMD_NEW_SAMPLE) == 0);
    assert(sp_state_dispatch(&st, SP_CMD_OPACITY_73) == 0);
    assert(sp_state_dispatch(&st, SP_CMD_UNDO) == 0);
    assert(sp_state_finish_pending(&st, 42u, st.doc_rev - 2u, 1) == 0);
    assert(st.pending_op == SP_PEND_NONE);

    sp_state_begin_pending(&st, SP_PEND_OPEN_STREAM, 44u, st.doc_rev, 4096);
    assert(sp_state_command_enabled(&st, SP_CMD_CANCEL) == 1);
    assert(sp_state_command_enabled(&st, SP_CMD_OPACITY_73) == 0);
    assert(sp_state_command_enabled(&st, SP_CMD_SAVE_COPY) == 0);
    assert(sp_state_command_enabled(&st, SP_CMD_OPEN) == 0);
    assert(sp_state_dispatch(&st, SP_CMD_LAYER_TOGGLE_VIS) == 0);
    assert(sp_state_finish_pending(&st, 44u, st.doc_rev, 1) == 1);
    assert(st.pending_op == SP_PEND_NONE);

    sp_state_begin_pending(&st, SP_PEND_SAVE_STREAM, 45u, st.doc_rev, 4096);
    assert(sp_state_command_enabled(&st, SP_CMD_CANCEL) == 1);
    assert(sp_state_command_enabled(&st, SP_CMD_UNDO) == 0);
    assert(sp_state_command_enabled(&st, SP_CMD_OPACITY_73) == 0);
    assert(sp_state_command_enabled(&st, SP_CMD_SAVE_COPY) == 0);
    assert(sp_state_dispatch(&st, SP_CMD_OPACITY_INC10) == 0);
    assert(sp_state_finish_pending(&st, 45u, st.doc_rev, 1) == 1);
    assert(st.pending_op == SP_PEND_NONE);

    sp_state_begin_pending(&st, SP_PEND_TILE_RENDER, 43u, st.doc_rev - 1u, 262144);
    assert(sp_state_finish_pending(&st, 43u, st.doc_rev - 1u, 1) == 0);
    assert(st.pending_op == SP_PEND_NONE);

    /* Guard against out-of-range selected_layer. */
    st.selected_layer = st.layer_count + 5u;
    assert(sp_state_command_enabled(&st, SP_CMD_OPACITY_DEC10) == 0);
    assert(sp_state_dispatch(&st, SP_CMD_LAYER_TOGGLE_VIS) == 0);
    assert(sp_state_commit_stroke(&st) == 0);
    st.selected_layer = 0u;

    /* Cancel active operation. */
    sp_state_begin_pending(&st, SP_PEND_SAVE_STREAM, 77u, st.doc_rev, 4096);
    assert(sp_state_request_cancel(&st) == 77u);
    assert(sp_state_finish_pending(&st, 77u, st.doc_rev, 0) == 1);
    assert(st.pending_op == SP_PEND_NONE && st.cancel_requested == 0);
}

static void test_ink_preview_clipping(void)
{
    SpInkDraft d;
    SpRect clip = {10, 10, 40, 30};
    int x, y;

    sp_ink_reset(&d, 64, 64, clip, 5u);
    /* Paint outside edges and across clip boundary with max brush diameter. */
    sp_ink_dab(&d, 0, 0, SP_BRUSH_MAX);
    sp_ink_segment(&d, -20, 20, 100, 20, 12);

    assert(d.has_ink == 1);
    for (y = 0; y < 64; ++y) {
        for (x = 0; x < 64; ++x) {
            int outside = (x < clip.x0 || x >= clip.x1 || y < clip.y0 || y >= clip.y1);
            if (outside) {
                assert(sp_ink_get(&d, x, y) == 0);
            }
        }
    }
    assert(sp_ink_get(&d, 20, 20) == 1);
    assert(sp_ink_clear_if_rev_matches(&d, 4u) == 0);
    assert(d.has_ink == 1);
    assert(sp_ink_clear_if_rev_matches(&d, 5u) == 1);
    assert(d.has_ink == 0);
}

static void test_layout_and_wire_formatters(void)
{
    SpLayout l640, l800;
    char json[256];
    uint8_t save_req[8];
    uint8_t rgba[4] = {255, 0, 128, 255};
    float pts[2][3] = {{10.0f, 20.0f, 1.0f}, {15.5f, 25.0f, 0.75f}};

    char decimal[24];
    assert(sp_fmt_u64(decimal, 0) == 1);
    assert(strcmp(decimal, "0") == 0);
    assert(sp_fmt_u64(decimal, UINT64_MAX) == 20);
    assert(strcmp(decimal, "18446744073709551615") == 0);

    sp_state_compute_layout(640, 480, &l640);
    assert(l640.doc_x >= 0 && l640.doc_x + l640.doc_w <= 640);
    assert(l640.doc_y >= 22 && l640.doc_y + l640.doc_h <= 480 - 24);
    assert(l640.layers_y >= 48 && l640.layers_y + l640.layers_h <= 480 - 28);
    assert(l640.tools_y >= 48 && l640.tools_y + l640.tools_h <= 480 - 28);
    assert(l640.tools_default_vis == 1 && l640.layers_default_vis == 1);
    assert(l640.dock_default_vis[SP_DOCK_LAYERS] == 1);
    assert(l640.tools_x + l640.tools_w <= l640.doc_x);
    assert(l640.doc_x + l640.doc_w <= l640.layers_x);
    assert(l640.doc_tab_x == l640.doc_x && l640.doc_tab_w == l640.doc_w);
    assert(l640.task_bar_x >= l640.doc_x &&
           l640.task_bar_x + l640.task_bar_w <= l640.doc_x + l640.doc_w);

    sp_state_compute_layout(800, 600, &l800);
    assert(l800.doc_x >= 0 && l800.doc_x + l800.doc_w <= 800);
    assert(l800.layers_x >= l800.doc_x + l800.doc_w);
    assert(l800.tools_x + l800.tools_w <= l800.doc_x);
    assert(l800.layers_y + l800.layers_h <= 600 - 28);
    assert(l800.layers_default_vis == 1 && l800.tools_default_vis == 1);

    assert(SP_OP_CAPS == 0x0001u);
    assert(SP_OP_INSPECT == 0x0011u);
    assert(SP_OP_SET_LAYER_OPACITY == 0x0020u);
    assert(SP_OP_APPLY_STROKE == 0x0021u);
    assert(SP_OP_SET_LAYER_VISIBLE == 0x0022u);
    assert(SP_OP_UNDO == 0x0030u);
    assert(SP_OP_REDO == 0x0031u);
    assert(SP_STREAM_KIND_OPEN_PCRAFT == 1u);
    assert(SP_STREAM_KIND_SAVE_PCRAFT == 2u);

    assert(sp_wire_fmt_set_opacity(json, sizeof(json), 3u, 73) > 0);
    assert(strcmp(json, "{\"layer_id\":3,\"opacity\":0.73}") == 0);
    assert(sp_wire_fmt_set_visible(json, sizeof(json), 3u, 0) > 0);
    assert(strcmp(json, "{\"layer_id\":3,\"visible\":false}") == 0);
    assert(sp_wire_fmt_set_opacity(json, sizeof(json), 123456789012345ULL, 100) > 0);
    assert(strcmp(json, "{\"layer_id\":123456789012345,\"opacity\":1.00}") == 0);
    assert(sp_wire_fmt_set_visible(json, sizeof(json), 0u, 1) > 0);
    assert(strcmp(json, "{\"layer_id\":0,\"visible\":true}") == 0);
    assert(sp_wire_fmt_apply_stroke(json, sizeof(json), 3u, rgba, 8, pts, 2) > 0);
    assert(strcmp(json,
                  "{\"layer_id\":3,\"color\":[1.000,0.000,0.502,1.000],"
                  "\"size\":8.0,\"points\":[[10.00,20.00,1.00],[15.50,25.00,0.75]]}") == 0);
    assert(sp_wire_fmt_live_paint_stroke(json, sizeof(json), "bs1", 3u, rgba,
                                         8, 80, 100, 75, 0, pts, 2) > 0);
    assert(strcmp(json,
                  "{\"cmd\":\"paint.stroke\",\"coalesce\":\"bs1\","
                  "\"params\":{\"layer_id\":3,\"color\":[1.000,0.000,0.502,1.000],"
                  "\"size\":8.0,\"hardness\":0.80,\"opacity\":1.00,\"flow\":0.75,"
                  "\"eraser\":false,\"points\":[[10.00,20.00,1.00],[15.50,25.00,0.75]]}}") == 0);
    assert(sp_wire_fmt_live_paint_stroke(json, sizeof(json), "bs\"2", 123456789012345ULL,
                                         rgba, 12, 150, -5, 50, 1, pts, 1) > 0);
    assert(strcmp(json,
                  "{\"cmd\":\"paint.stroke\",\"coalesce\":\"bs\\\"2\","
                  "\"params\":{\"layer_id\":123456789012345,\"color\":[1.000,0.000,0.502,1.000],"
                  "\"size\":12.0,\"hardness\":1.00,\"opacity\":0.00,\"flow\":0.50,"
                  "\"eraser\":true,\"points\":[[10.00,20.00,1.00]]}}") == 0);
    assert(sp_wire_fmt_live_paint_stroke(json, sizeof(json), NULL, 3u, rgba,
                                         8, 80, 100, 100, 0, pts, 1) > 0);
    assert(strcmp(json,
                  "{\"cmd\":\"paint.stroke\","
                  "\"params\":{\"layer_id\":3,\"color\":[1.000,0.000,0.502,1.000],"
                  "\"size\":8.0,\"hardness\":0.80,\"opacity\":1.00,\"flow\":1.00,"
                  "\"eraser\":false,\"points\":[[10.00,20.00,1.00]]}}") == 0);
    assert(sp_wire_fmt_live_paint_stroke(NULL, sizeof(json), "bs1", 3u, rgba,
                                         8, 80, 100, 100, 0, pts, 1) < 0);
    assert(sp_wire_fmt_live_paint_stroke(json, 16u, "bs1", 3u, rgba,
                                         8, 80, 100, 100, 0, pts, 1) < 0);
    assert(sp_wire_fmt_live_paint_stroke(json, sizeof(json), "bs1", 3u, rgba,
                                         8, 80, 100, 100, 0, pts, 0) < 0);
    {
        float neg_pts[2][3] = {{-1.236f, -0.001f, 0.0f}, {1234.566f, 0.004f, 0.999f}};
        assert(sp_wire_fmt_apply_stroke(json, sizeof(json), 123456789012345ULL, rgba, 8, neg_pts, 2) > 0);
        assert(strcmp(json,
                      "{\"layer_id\":123456789012345,\"color\":[1.000,0.000,0.502,1.000],"
                      "\"size\":8.0,\"points\":[[-1.24,0.00,0.00],[1234.57,0.00,1.00]]}") == 0);
    }

    sp_wire_fmt_save_read(save_req, 0x01020304u, 0x00008000u);
    assert(save_req[0] == 0x04u && save_req[3] == 0x01u);
    assert(save_req[4] == 0x00u && save_req[5] == 0x80u);
}

static void test_caps_inspect_edit_json_and_swizzle(void)
{
    const char *caps_json =
        "{\"engine\":\"sheepphoto-photocraft-headless\",\"engine_variant\":\"v2\","
        "\"engine_build\":\"sheepphoto-0.24.6-abi0.4-v2\",\"abi_version\":4,"
        "\"photocraft_version\":\"0.24.6\",\"stream_chunk_bytes\":32768,"
        "\"max_tile_dim\":1024,\"supported_ops\":[\"caps\",\"stream_commit\"]}";
    const char *inspect_json =
        "{\"handle\":1,\"revision\":0,\"width\":2048,\"height\":2048,"
        "\"color_mode\":\"Rgb\",\"layer_count\":3,\"has_icc\":true,"
        "\"icc_bytes\":652,\"undo_depth\":0,\"redo_depth\":0,"
        "\"unsupported_features\":[],\"lossy_save_risks\":[\"unknown_key\"],"
        "\"layers\":["
        "{\"id\":2,\"name\":\"BackgroundCanvas\",\"kind\":\"raster\",\"visible\":true,"
        "\"opacity\":1.0,\"has_mask\":false,\"children\":[]},"
        "{\"id\":4,\"name\":\"ForegroundGroup\",\"kind\":\"group\",\"visible\":true,"
        "\"opacity\":1.0,\"has_mask\":false,\"children\":["
        "{\"id\":3,\"name\":\"TopDetail\",\"kind\":\"raster\",\"visible\":false,"
        "\"opacity\":0.73,\"has_mask\":true,\"children\":[]}"
        "]}]}";
    const char *stroke_json =
        "{\"layer_id\":3,\"dirty_rect\":[505,515,763,733],\"revision\":2,"
        "\"undo_depth\":2,\"redo_depth\":0,\"undo_evictions\":0}";
    SpCapsInfo caps;
    SpInspectInfo info;
    SpEditReplyInfo erep;
    SpAppState st;
    uint8_t rgba[8] = {200, 100, 50, 255, 255, 0, 0, 0};
    uint8_t argb[8];

    assert(sp_wire_parse_caps(caps_json, strlen(caps_json), &caps) == 1);
    assert(strcmp(caps.engine_variant, "v2") == 0);
    assert(strcmp(caps.photocraft_version, "0.24.6") == 0);
    assert(caps.abi_version == 4u && caps.stream_chunk_bytes == 32768u);
    assert(caps.max_tile_dim == 1024u);

    assert(sp_wire_parse_inspect(inspect_json, strlen(inspect_json), &info) == 1);
    assert(info.handle == 1u && info.width == 2048u && info.height == 2048u);
    assert(info.layer_count == 3u && info.parsed_layers == 3u);
    assert(info.has_icc == 1 && info.icc_bytes == 652u && info.warning_count == 1u);
    assert(info.layers[0].id == 2u && strcmp(info.layers[0].name, "BackgroundCanvas") == 0);
    assert(info.layers[1].id == 4u && info.layers[1].is_group == 1u);
    assert(info.layers[2].id == 3u && info.layers[2].has_mask == 1u);
    assert(info.layers[2].visible == 0u && info.layers[2].opacity_pct == 73u);

    sp_state_init(&st);
    st.closing = 1;
    sp_state_apply_inspect(&st, &info, "Reference.pcraft");
    assert(st.doc_loaded == 1 && st.closing == 0 && st.dirty == 0);
    assert(st.doc_w == 2048u && st.doc_h == 2048u && st.layer_count == 3u);
    assert(st.selected_layer == 2u); /* raster layer selected, not group */

    assert(sp_wire_parse_edit_reply(stroke_json, strlen(stroke_json), &erep) == 1);
    assert(erep.revision == 2u && erep.undo_depth == 2u && erep.redo_depth == 0u);
    assert(erep.has_dirty_rect == 1);
    assert(erep.dirty_rect[0] == 505 && erep.dirty_rect[1] == 515 &&
           erep.dirty_rect[2] == 763 && erep.dirty_rect[3] == 733);

    /* Reject malformed JSON cleanly. */
    assert(sp_wire_parse_caps("{}", 2, &caps) == 0);
    assert(sp_wire_parse_inspect("{\"handle\":0}", 12, &info) == 0);
    assert(sp_wire_parse_edit_reply("{\"undo_depth\":1}", 16, &erep) == 0);

    /* Verify opaque RGBA->ARGB swizzle and transparent checkerboard composite. */
    sp_rgba8_to_qd_argb(rgba, argb, 2, 1, 8, 0, 0);
    assert(argb[0] == 0xFFu && argb[1] == 200u && argb[2] == 100u && argb[3] == 50u);
    assert(argb[4] == 0xFFu && argb[5] == 0xF2u && argb[6] == 0xF2u && argb[7] == 0xF2u);
}

static void test_stream_kind_for_hfs_type(void)
{
    assert(sp_stream_kind_for_hfs_type(0x50437266u) == SP_STREAM_KIND_OPEN_PCRAFT); /* 'PCrf' */
    assert(sp_stream_kind_for_hfs_type(0x38425053u) == SP_STREAM_KIND_OPEN_PSD);    /* '8BPS' */
    assert(sp_stream_kind_for_hfs_type(0x504E4766u) == SP_STREAM_KIND_OPEN_PNG);    /* 'PNGf' */
    assert(sp_stream_kind_for_hfs_type(0x4A504547u) == SP_STREAM_KIND_OPEN_JPEG);   /* 'JPEG' */
    assert(sp_stream_kind_for_hfs_type(0x54494646u) == SP_STREAM_KIND_OPEN_TIFF);   /* 'TIFF' */
    assert(sp_stream_kind_for_hfs_type(0x47494666u) == SP_STREAM_KIND_OPEN_GIF);    /* 'GIFf' */
    assert(sp_stream_kind_for_hfs_type(0x424D5066u) == SP_STREAM_KIND_OPEN_BMP);    /* 'BMPf' */
    assert(sp_stream_kind_for_hfs_type(0x57454250u) == SP_STREAM_KIND_OPEN_WEBP);   /* 'WEBP' */
    assert(sp_stream_kind_for_hfs_type(0x2A2A2A2Au) == 0u);                         /* '****' */
    assert(sp_stream_kind_for_hfs_type(0x54455854u) == 0u);                         /* 'TEXT' */
    assert(sp_stream_kind_for_hfs_type(0u) == 0u);
}

static void test_stroke_collector(void)
{
    SpStrokeCollector sc;
    static char json[8192];
    uint8_t rgba[4] = {20, 40, 200, 255};
    SpPaintStrokeOpts opts;
    SpAppState st;
    int x, y, i, n;
    int found_corner = 0;

    /* 1. 2-segment polyline stepped at 1px increments: (250,250) -> (450,150) -> (500,320). */
    sp_stroke_collector_init(&sc, 250, 250);
    for (i = 1; i <= 200; ++i) {
        x = 250 + i;
        y = 250 - (i / 2);
        sp_stroke_collector_push(&sc, x, y);
    }
    for (i = 1; i <= 170; ++i) {
        x = 450 + ((50 * i) / 170);
        y = 150 + i;
        sp_stroke_collector_push(&sc, x, y);
    }
    sp_stroke_collector_finish(&sc);
    assert(sc.has_tail == 0 && sc.last_x == 500 && sc.last_y == 320);
    assert(sc.count <= SP_STROKE_COLLECT_MAX);
    assert(sc.count > 16u);
    assert(sc.pts[0][0] == 250.0f && sc.pts[0][1] == 250.0f);
    assert(sc.pts[sc.count - 1u][0] == 500.0f && sc.pts[sc.count - 1u][1] == 320.0f);
    for (size_t k = 0u; k < sc.count; ++k) {
        float dx = sc.pts[k][0] - 450.0f;
        float dy = sc.pts[k][1] - 150.0f;
        if (dx < 0.0f) dx = -dx;
        if (dy < 0.0f) dy = -dy;
        if (dx + dy <= (float)sc.min_step) {
            found_corner = 1;
            break;
        }
    }
    assert(found_corner == 1);

    /* 2. Very long stroke (2000 points): bounded count, endpoints preserved, fits in 8192B. */
    sp_stroke_collector_init(&sc, 5, 7);
    for (i = 1; i <= 2000; ++i) {
        sp_stroke_collector_push(&sc, 5 + i, 7 + (i % 137));
    }
    sp_stroke_collector_finish(&sc);
    assert(sc.has_tail == 0 && sc.last_x == 2005 && sc.last_y == 7 + (2000 % 137));
    assert(sc.count <= SP_STROKE_COLLECT_MAX);
    assert(sc.pts[0][0] == 5.0f && sc.pts[0][1] == 7.0f);
    assert(sc.pts[sc.count - 1u][0] == 2005.0f &&
           sc.pts[sc.count - 1u][1] == (float)(7 + (2000 % 137)));

    n = sp_wire_fmt_apply_stroke(json, sizeof(json), 42u, rgba, 10, sc.pts, sc.count);
    assert(n > 0 && (size_t)n < sizeof(json));
    assert(strstr(json, "[2005.00,") != NULL);

    sp_state_init(&st);
    sp_paint_stroke_opts_from_state(&st, 42u, &opts);
    n = sp_wire_fmt_paint_tool_stroke(json, sizeof(json), "paint.pencil",
                                      &opts, sc.pts, sc.count);
    assert(n > 0 && (size_t)n < sizeof(json));
    assert(strstr(json, "[2005.00,") != NULL);

    /* Verify clean -1 when cap is exhausted. */
    assert(sp_wire_fmt_apply_stroke(json, 64u, 42u, rgba, 10, sc.pts, sc.count) == -1);
    assert(sp_wire_fmt_paint_tool_stroke(json, 64u, "paint.pencil",
                                         &opts, sc.pts, sc.count) == -1);

    /* 3. Stationary click (0 pushes). */
    sp_stroke_collector_init(&sc, 123, 456);
    sp_stroke_collector_finish(&sc);
    assert(sc.count == 1u);
    assert(sc.pts[0][0] == 123.0f && sc.pts[0][1] == 456.0f && sc.pts[0][2] == 1.0f);
}

static void test_stroke_dirty_view_rect(void)
{
    int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    float single[1][3] = { { 100.0f, 120.0f, 1.0f } };
    float multi[3][3] = { { 50.0f, 60.0f, 1.0f }, { 80.0f, 90.0f, 1.0f }, { 70.0f, 40.0f, 1.0f } };
    float outside[1][3] = { { 500.0f, 500.0f, 1.0f } };
    float neg_frac[1][3] = { { -1.25f, -0.5f, 1.0f } };
    float bad_nan[1][3] = { { 0.0f / 0.0f, 10.0f, 1.0f } };
    float huge_pt[1][3] = { { 1e20f, 10.0f, 1.0f } };

    /* 1. Single dab at 100% zoom, no scroll. */
    assert(sp_stroke_dirty_view_rect(single, 1u, 20, 0, 0, 100, 352, 320,
                                     &x0, &y0, &x1, &y1) == 1);
    assert(x0 == 80 && y0 == 100 && x1 == 121 && y1 == 141);

    /* 2. Multi-point stroke with scroll offset and 200% zoom. */
    assert(sp_stroke_dirty_view_rect(multi, 3u, 10, 40, 20, 200, 352, 320,
                                     &x0, &y0, &x1, &y1) == 1);
    assert(x0 == 0 && x1 == 110);
    assert(y0 == 12 && y1 == 170);

    /* 3. 50% zoom + viewport clamping on right/bottom edge (exact coords). */
    assert(sp_stroke_dirty_view_rect(single, 1u, 40, 0, 0, 50, 60, 60,
                                     &x0, &y0, &x1, &y1) == 1);
    /* pad=28, dx=[72..129], dy=[92..149], 50% => x=[34..60], y=[44..60]. */
    assert(x0 == 34 && y0 == 44 && x1 == 60 && y1 == 60);

    /* 4. Zoom <= 0 defaults to 100%, negative scroll clamps to 0, brush_size == 0 uses min pad 8. */
    assert(sp_stroke_dirty_view_rect(single, 1u, 0, -50, -30, 0, 352, 320,
                                     &x0, &y0, &x1, &y1) == 1);
    assert(x0 == 90 && y0 == 110 && x1 == 111 && y1 == 131);

    /* 5. Zoom > 3200 clamps to 3200 without overflow; negative fractions floor properly. */
    assert(sp_stroke_dirty_view_rect(neg_frac, 1u, 4, 0, 0, 9999, 352, 320,
                                     &x0, &y0, &x1, &y1) == 1);
    /* dx=[-12..10] -> vx=[0..322], dy=[-11..11] -> vy=[0..320]. */
    assert(x0 == 0 && y0 == 0 && x1 == 322 && y1 == 320);

    /* 6. Completely off-screen stroke, huge point, and NaN point return 0 cleanly. */
    assert(sp_stroke_dirty_view_rect(outside, 1u, 10, 0, 0, 100, 352, 320,
                                     &x0, &y0, &x1, &y1) == 0);
    assert(sp_stroke_dirty_view_rect(bad_nan, 1u, 10, 0, 0, 100, 352, 320,
                                     &x0, &y0, &x1, &y1) == 0);
    assert(sp_stroke_dirty_view_rect(huge_pt, 1u, 10, 0, 0, 100, 352, 320,
                                     &x0, &y0, &x1, &y1) == 0);

    /* 7. Invalid args and NULL out-pointers are safe. */
    assert(sp_stroke_dirty_view_rect(NULL, 1u, 10, 0, 0, 100, 352, 320,
                                     &x0, &y0, &x1, &y1) == 0);
    assert(sp_stroke_dirty_view_rect(single, 0u, 10, 0, 0, 100, 352, 320,
                                     &x0, &y0, &x1, &y1) == 0);
    assert(sp_stroke_dirty_view_rect(single, 1u, 10, 0, 0, 100, 352, 0,
                                     &x0, &y0, &x1, &y1) == 0);
    assert(sp_stroke_dirty_view_rect(single, 1u, 10, 0, 0, 100, 352, 320,
                                     NULL, NULL, NULL, NULL) == 1);
}

int main(void)
{
    test_modal_idle_pause();
    test_closed_palette_menu_parity();
    test_opacity_undo_redo_and_save_copy_dirty();
    test_ink_preview_clipping();
    test_layout_and_wire_formatters();
    test_caps_inspect_edit_json_and_swizzle();
    test_stream_kind_for_hfs_type();
    test_stroke_collector();
    test_stroke_dirty_view_rect();
    printf("test_sheepphoto_state: ALL TESTS PASSED\n");
    return 0;
}
