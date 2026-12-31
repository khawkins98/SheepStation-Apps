#include "sp_color_ui.h"
#include "sp_dialog.h"
#include "sp_docwin.h"
#include "sp_info_ui.h"
#include "sp_layers_ui.h"
#include "sp_menus.h"
#include "sp_state.h"
#include "sp_tools_ui.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int rects_overlap(int ax, int ay, int aw, int ah,
                         int bx, int by, int bw, int bh)
{
    if (ax + aw <= bx || bx + bw <= ax) return 0;
    if (ay + ah <= by || by + bh <= ay) return 0;
    return 1;
}

static void test_layers_history_insets_and_mask_hit(void)
{
    int lx = 0, rx = 0, rmargin = 0, hx = 0, hrx = 0, hrmargin = 0;
    int mask_li = -1;
    SpAppState st;

    assert(sp_layers_text_insets_valid(SP_LAYERS_PALETTE_W, &lx, &rx, &rmargin) == 1);
    assert(lx >= 8);
    assert(SP_LAYERS_LIST_LEFT >= 8);
    assert(rx - (SP_LAYERS_LIST_LEFT + SP_LAYERS_EYE_COL_W) >= 8);
    assert(rmargin >= 8);

    assert(sp_history_text_insets_valid(SP_HISTORY_PALETTE_W, &hx, &hrx, &hrmargin) == 1);
    assert(hx >= 8);
    assert(SP_HISTORY_LIST_LEFT >= 8);
    assert(hrx - SP_HISTORY_LIST_LEFT >= 8);
    assert(hrmargin >= 8);

    /* Mask badge click hit-testing on TopPattern (display row 0 -> index 2, has_mask == 1). */
    sp_state_load_demo_doc(&st, "MaskDemo.pcraft", 256, 256);
    assert(st.layers[2].has_mask == 1);
    assert(st.layers[0].has_mask == 0);
    /* Right edge of list = 196 - 22 = 174; badge = 150..170. */
    assert(sp_layers_hit_mask_badge(160, SP_LAYERS_LIST_TOP + 10,
                                    SP_LAYERS_PALETTE_W, SP_LAYERS_LIST_TOP + 1,
                                    SP_LAYERS_ROW_H, 0, &st, &mask_li) == 1);
    assert(mask_li == 2);
    /* Row 2 (index 0) has no mask, must not match badge. */
    assert(sp_layers_hit_mask_badge(160, SP_LAYERS_LIST_TOP + 1 + SP_LAYERS_ROW_H * 2 + 8,
                                    SP_LAYERS_PALETTE_W, SP_LAYERS_LIST_TOP + 1,
                                    SP_LAYERS_ROW_H, 0, &st, &mask_li) == 0);
    /* Outside badge x-range must not match. */
    assert(sp_layers_hit_mask_badge(90, SP_LAYERS_LIST_TOP + 10,
                                    SP_LAYERS_PALETTE_W, SP_LAYERS_LIST_TOP + 1,
                                    SP_LAYERS_ROW_H, 0, &st, &mask_li) == 0);
}

static void test_color_and_swatches(void)
{
    static const uint8_t kSamples[][3] = {
        {0, 0, 0}, {255, 255, 255}, {255, 0, 0}, {0, 255, 0},
        {0, 0, 255}, {255, 255, 0}, {0, 255, 255}, {255, 0, 255},
        {24, 88, 180}, {180, 120, 60}, {128, 128, 128}
    };
    size_t i;
    char hex[8];
    uint8_t rgba[4] = {0x18, 0x58, 0xB4, 0xFF};
    uint8_t rgb[3];
    int sidx = -1;

    for (i = 0; i < sizeof(kSamples) / sizeof(kSamples[0]); ++i) {
        int h = 0, s = 0, b = 0;
        uint8_t r2 = 0, g2 = 0, b2 = 0;
        int dr, dg, db;
        sp_color_rgb_to_hsb(kSamples[i][0], kSamples[i][1], kSamples[i][2], &h, &s, &b);
        assert(h >= 0 && h <= 360);
        assert(s >= 0 && s <= 100);
        assert(b >= 0 && b <= 100);
        sp_color_hsb_to_rgb(h, s, b, &r2, &g2, &b2);
        dr = (int)r2 - (int)kSamples[i][0];
        dg = (int)g2 - (int)kSamples[i][1];
        db = (int)b2 - (int)kSamples[i][2];
        /* Integer H/S/B quantization round-trip stays within <= 4/255 per channel. */
        assert(dr >= -4 && dr <= 4);
        assert(dg >= -4 && dg <= 4);
        assert(db >= -4 && db <= 4);
    }

    sp_color_fmt_hex(rgba, hex);
    assert(strcmp(hex, "#1858B4") == 0);

    assert(sp_color_swatch_count() == 48);
    assert(sp_color_swatch_get(0, rgb) == 1 && rgb[0] == 0 && rgb[1] == 0 && rgb[2] == 0);
    assert(sp_color_swatch_get(7, rgb) == 1 && rgb[0] == 255 && rgb[1] == 255 && rgb[2] == 255);
    assert(sp_color_swatch_get(47, rgb) == 1);
    assert(sp_color_swatch_get(48, rgb) == 0);
    assert(sp_color_swatch_get(-1, rgb) == 0);

    assert(sp_color_swatch_hit(15, 120, &sidx) == 1 && sidx == 0);
    assert(sp_color_swatch_hit(15 + 7 * 22, 120 + 5 * 15, &sidx) == 1 && sidx == 47);
    assert(sp_color_swatch_hit(2, 120, &sidx) == 0);
    assert(sp_color_hit_fg_swatch(16, 16) == 1);
    assert(sp_color_hit_bg_swatch(38, 32) == 1);
    assert(sp_color_hit_bg_swatch(16, 16) == 0);
}

static void test_info_and_tool_options_all_14_tools(void)
{
    SpAppState st;
    char buf[128];
    int p, t;

    for (p = 0; p < (int)SP_ZOOM_PRESET_COUNT; ++p) {
        int z = sp_info_slider_to_zoom(p);
        assert(z >= 25 && z <= 800);
        assert(sp_info_zoom_to_slider(z) == p);
    }

    sp_state_load_demo_doc(&st, "InfoDoc.pcraft", 640, 480);
    sp_info_format_cursor(&st, buf, sizeof(buf));
    assert(strstr(buf, "--") != NULL);
    st.has_cursor = 1;
    st.cursor_doc_x = 123;
    st.cursor_doc_y = 45;
    sp_info_format_cursor(&st, buf, sizeof(buf));
    assert(strcmp(buf, "X: 123   Y: 45") == 0);

    st.has_sample = 1;
    st.sample_rgba[0] = 10; st.sample_rgba[1] = 20;
    st.sample_rgba[2] = 30; st.sample_rgba[3] = 255;
    sp_info_format_rgba(&st, buf, sizeof(buf));
    assert(strcmp(buf, "RGBA: 10, 20, 30, 255") == 0);

    st.has_selection = 1;
    st.sel_bounds_w = 80;
    st.sel_bounds_h = 60;
    sp_info_format_sel(&st, buf, sizeof(buf));
    assert(strcmp(buf, "Sel: 80 x 60 px") == 0);

    sp_info_format_doc(&st, buf, sizeof(buf));
    assert(strcmp(buf, "640x480  RGBA/8") == 0);

    /* Every single one of the 14 tools must have a real, non-placeholder descriptor. */
    for (t = 0; t < (int)SP_TOOL_COUNT; ++t) {
        int len;
        st.active_tool = (SpTool)t;
        len = sp_tools_options_summary(&st, buf, sizeof(buf));
        assert(len > 0);
        assert(strstr(buf, "Drag on canvas or use menus.") == NULL);
    }
}

static void test_rulers_zoom_and_shortcuts(void)
{
    SpDocWindow dw;
    SpAppState st;
    int maj = 0, min = 0;
    int ax = 0, ay = 0, bx = 0, by = 0;

    sp_docwin_ruler_step(25, &maj, &min);
    assert(maj == 250 && min == 50);
    sp_docwin_ruler_step(50, &maj, &min);
    assert(maj == 100 && min == 25);
    sp_docwin_ruler_step(100, &maj, &min);
    assert(maj == 50 && min == 10);
    sp_docwin_ruler_step(400, &maj, &min);
    assert(maj == 20 && min == 5);

    /* Centered zoom keeps anchor doc pixel under cursor (anchor_vx, anchor_vy). */
    memset(&dw, 0, sizeof(dw));
    dw.canvas_w = 400;
    dw.canvas_h = 300;
    dw.zoom_pct = 100;
    dw.scroll_x = 100;
    dw.scroll_y = 80;
    sp_docwin_view_to_doc(&dw, 200, 150, &ax, &ay);
    sp_docwin_zoom_centered(&dw, 2000, 2000, 200, 200, 150);
    assert(dw.zoom_pct == 200);
    sp_docwin_view_to_doc(&dw, 200, 150, &bx, &by);
    assert(bx == ax && by == ay);

    sp_state_load_demo_doc(&st, "Keys.pcraft", 512, 512);
    assert(sp_state_map_shortcut_key(&st, 'v', 0, 0) == SP_CMD_TOOL_MOVE);
    assert(sp_state_map_shortcut_key(&st, 'M', 0, 0) == SP_CMD_TOOL_MARQUEE_RECT);
    st.active_tool = SP_TOOL_MARQUEE_RECT;
    assert(sp_state_map_shortcut_key(&st, 'm', 0, 0) == SP_CMD_TOOL_MARQUEE_ELL);
    assert(sp_state_map_shortcut_key(&st, 'l', 0, 0) == SP_CMD_TOOL_LASSO);
    assert(sp_state_map_shortcut_key(&st, 'w', 0, 0) == SP_CMD_TOOL_MAGIC_WAND);
    assert(sp_state_map_shortcut_key(&st, 'c', 0, 0) == SP_CMD_TOOL_CROP);
    assert(sp_state_map_shortcut_key(&st, 'b', 0, 0) == SP_CMD_TOOL_BRUSH);
    assert(sp_state_map_shortcut_key(&st, 'e', 0, 0) == SP_CMD_TOOL_ERASER);
    assert(sp_state_map_shortcut_key(&st, 'g', 0, 0) == SP_CMD_TOOL_BUCKET);
    st.active_tool = SP_TOOL_BUCKET;
    assert(sp_state_map_shortcut_key(&st, 'g', 0, 0) == SP_CMD_TOOL_GRADIENT);
    assert(sp_state_map_shortcut_key(&st, 'i', 0, 0) == SP_CMD_TOOL_EYEDROPPER);
    assert(sp_state_map_shortcut_key(&st, 't', 0, 0) == SP_CMD_TOOL_TYPE);
    assert(sp_state_map_shortcut_key(&st, 'h', 0, 0) == SP_CMD_TOOL_HAND);
    assert(sp_state_map_shortcut_key(&st, 'z', 0, 0) == SP_CMD_TOOL_ZOOM);
    assert(sp_state_map_shortcut_key(&st, 'x', 0, 0) == SP_CMD_SWAP_COLORS);
    assert(sp_state_map_shortcut_key(&st, 'd', 0, 0) == SP_CMD_RESET_COLORS);
    assert(sp_state_map_shortcut_key(&st, '[', 0, 0) == SP_CMD_BRUSH_SMALLER);
    assert(sp_state_map_shortcut_key(&st, ']', 0, 0) == SP_CMD_BRUSH_LARGER);
    assert(sp_state_map_shortcut_key(&st, '1', 0, 0) == SP_CMD_OPACITY_10);
    assert(sp_state_map_shortcut_key(&st, '5', 0, 0) == SP_CMD_OPACITY_50);
    assert(sp_state_map_shortcut_key(&st, '9', 0, 0) == SP_CMD_OPACITY_90);
    assert(sp_state_map_shortcut_key(&st, '0', 0, 0) == SP_CMD_OPACITY_100);

    /* Ignored when Cmd key held, TextEdit active, or modal open. */
    assert(sp_state_map_shortcut_key(&st, 'b', 1, 0) == 0);
    assert(sp_state_map_shortcut_key(&st, 'b', 0, 1) == 0);
    sp_state_modal_enter(&st);
    assert(sp_state_map_shortcut_key(&st, 'b', 0, 0) == 0);
    sp_state_modal_exit(&st);
    assert(sp_state_map_shortcut_key(&st, 'b', 0, 0) == SP_CMD_TOOL_BRUSH);
}

static void test_engine_wire_encoding(void)
{
    char buf[512];
    uint8_t fg[4] = {255, 0, 128, 255};
    uint8_t bg[4] = {0, 255, 255, 255};
    uint8_t out_rgba[4] = {0};
    int sx = 0, sy = 0;

    assert(sp_wire_fmt_gradient(buf, sizeof(buf), 10, 20, 200, 180,
                                fg, bg, 1, 1, 75) > 0);
    assert(strstr(buf, "\"cmd\":\"paint.gradient\"") != NULL);
    assert(strstr(buf, "\"layer_id\"") == NULL);
    assert(strstr(buf, "\"from\":[10,20]") != NULL);
    assert(strstr(buf, "\"to\":[200,180]") != NULL);
    assert(strstr(buf, "\"start_color\":[1.000,0.000,0.502,1.000]") != NULL);
    assert(strstr(buf, "\"end_color\":[0.000,1.000,1.000,1.000]") != NULL);
    assert(strstr(buf, "\"shape\":\"radial\"") != NULL);
    assert(strstr(buf, "\"reverse\":true") != NULL);
    assert(strstr(buf, "\"opacity\":0.75") != NULL);

    /* Gradient targeting raster layer TopPattern (id=12) inside group ForegroundGroup (id=13). */
    assert(sp_wire_fmt_gradient_for_layer(buf, sizeof(buf), 12u, 64, 54, 344, 254,
                                          fg, bg, 0, 0, 100) > 0);
    assert(strcmp(buf,
                  "{\"cmd\":\"paint.gradient\",\"params\":{"
                  "\"layer_id\":12,"
                  "\"from\":[64,54],\"to\":[344,254],"
                  "\"start_color\":[1.000,0.000,0.502,1.000],"
                  "\"end_color\":[0.000,1.000,1.000,1.000],"
                  "\"shape\":\"linear\",\"reverse\":false,\"opacity\":1.00}}") == 0);

    assert(sp_wire_fmt_paint_fill(buf, sizeof(buf), 42, 99, fg, 48, 0, 80) > 0);
    assert(strstr(buf, "\"cmd\":\"paint.fill\"") != NULL);
    assert(strstr(buf, "\"layer_id\"") == NULL);
    assert(strstr(buf, "\"x\":42") != NULL);
    assert(strstr(buf, "\"y\":99") != NULL);
    assert(strstr(buf, "\"tolerance\":48") != NULL);
    assert(strstr(buf, "\"contiguous\":false") != NULL);
    assert(strstr(buf, "\"anti_alias\":true") != NULL);
    assert(strstr(buf, "\"opacity\":0.80") != NULL);
    assert(strstr(buf, "\"color\":[1.000,0.000,0.502,1.000]") != NULL);

    /* paint.fill targeting explicit layer_id (including large 64-bit id) matches exec_paint_fill. */
    {
        char buf0[512];
        assert(sp_wire_fmt_paint_fill_for_layer(buf0, sizeof(buf0), 42, 99, fg, 48, 0, 80, 0u) > 0);
        assert(strcmp(buf0, buf) == 0);
    }
    assert(sp_wire_fmt_paint_fill_for_layer(buf, sizeof(buf), 42, 99, fg, 48, 1, 100, 12u) > 0);
    assert(strcmp(buf,
                  "{\"cmd\":\"paint.fill\",\"params\":{"
                  "\"layer_id\":12,"
                  "\"x\":42,\"y\":99,\"tolerance\":48,\"contiguous\":true,"
                  "\"anti_alias\":true,\"opacity\":1.00,"
                  "\"color\":[1.000,0.000,0.502,1.000]}}") == 0);
    assert(sp_wire_fmt_paint_fill_for_layer(buf, sizeof(buf), 1, 2, fg, 32, 1, 50,
                                            UINT64_C(9007199254740993)) > 0);
    assert(strstr(buf, "\"layer_id\":9007199254740993,") != NULL);
    /* Small / truncated capacity must return -1 cleanly. */
    assert(sp_wire_fmt_paint_fill_for_layer(buf, 32u, 42, 99, fg, 48, 1, 100, 12u) == -1);
    assert(sp_wire_fmt_paint_fill_for_layer(buf, 120u, 42, 99, fg, 48, 1, 100, 12u) == -1);

    assert(sp_wire_fmt_layer_translate(buf, sizeof(buf), -15, 22, 7u) > 0);
    assert(strcmp(buf, "{\"cmd\":\"layer.translate\",\"params\":{\"layer_id\":7,\"dx\":-15,\"dy\":22}}") == 0);

    assert(sp_wire_fmt_color_sample(buf, sizeof(buf), 12, 34) > 0);
    assert(strcmp(buf, "{\"cmd\":\"color.sample\",\"params\":{\"x\":12,\"y\":34}}") == 0);

    {
        static const char kSampleReply[] =
            "{\"x\":12,\"y\":34,\"rgba\":[0.5,0.25,1.0,1.0],\"rgba8\":[128,64,255,255]}";
        assert(sp_wire_parse_color_sample(kSampleReply, strlen(kSampleReply),
                                          out_rgba, &sx, &sy) == 1);
        assert(sx == 12 && sy == 34);
        assert(out_rgba[0] == 128 && out_rgba[1] == 64 &&
               out_rgba[2] == 255 && out_rgba[3] == 255);
    }
}

static void test_layouts_no_overlap(void)
{
    static const int kSizes[4][2] = {
        {800, 600}, {1024, 768}, {1152, 870}, {1200, 720}
    };
    int i;
    for (i = 0; i < 4; ++i) {
        int sw = kSizes[i][0], sh = kSizes[i][1];
        SpLayout l;
        sp_state_compute_layout(sw, sh, &l);

        /* Doc + title bar (22 px above doc_y) never overlaps Tool Options. */
        assert(!rects_overlap(l.options_x, l.options_y, l.options_w, l.options_h,
                              l.doc_x, l.doc_y - 22, l.doc_w, l.doc_h + 22));
        assert(!rects_overlap(l.tools_x, l.tools_y, l.tools_w, l.tools_h,
                              l.doc_x, l.doc_y, l.doc_w, l.doc_h));
        assert(!rects_overlap(l.layers_x, l.layers_y, l.layers_w, l.layers_h,
                              l.doc_x, l.doc_y, l.doc_w, l.doc_h));
        assert(!rects_overlap(l.layers_x, l.layers_y, l.layers_w, l.layers_h,
                              l.history_x, l.history_y, l.history_w, l.history_h));
        assert(l.tools_x + l.tools_w <= l.doc_x);
        assert(l.doc_x + l.doc_w <= l.layers_x);

        if (sw >= 1120) {
            /* All 6 palettes visible simultaneously with zero overlaps! */
            assert(l.color_default_vis == 1);
            assert(l.info_default_vis == 1);
            assert(!rects_overlap(l.color_x, l.color_y, l.color_w, l.color_h,
                                  l.doc_x, l.doc_y, l.doc_w, l.doc_h));
            assert(!rects_overlap(l.info_x, l.info_y, l.info_w, l.info_h,
                                  l.doc_x, l.doc_y, l.doc_w, l.doc_h));
            assert(!rects_overlap(l.color_x, l.color_y, l.color_w, l.color_h,
                                  l.info_x, l.info_y, l.info_w, l.info_h));
            assert(!rects_overlap(l.color_x, l.color_y, l.color_w, l.color_h,
                                  l.layers_x, l.layers_y, l.layers_w, l.layers_h));
            assert(!rects_overlap(l.info_x, l.info_y, l.info_w, l.info_h,
                                  l.history_x, l.history_y, l.history_w, l.history_h));
            assert(l.color_x + l.color_w <= l.layers_x);
            assert(l.doc_x + l.doc_w <= l.color_x);
        } else {
            assert(l.color_default_vis == 0);
            assert(l.info_default_vis == 0);
        }
    }
}

static void test_menus_m5_items_and_limits(void)
{
    static SpSchemaCatalog cat;
    static SpMenuModel model;
    SpAppState st;
    const SpMenuDef *m;
    const char *schema_path = getenv("SP_M1_SCHEMA_JSON");
    int found_about = 0, found_rulers = 0, found_gallery = 0;
    int found_dock[SP_DOCK_COUNT] = {0};
    int found_task_bar = 0, found_help = 0, found_type = 0;
    uint32_t i;

    sp_schema_init(&cat);
    if (schema_path && schema_path[0]) {
        FILE *f = fopen(schema_path, "rb");
        if (f) {
            static char jbuf[131072];
            size_t n = fread(jbuf, 1, sizeof(jbuf) - 1u, f);
            uint32_t next_off = 0u;
            int has_more = 0;
            fclose(f);
            jbuf[n] = '\0';
            (void)sp_schema_parse_page(&cat, jbuf, n, &next_off, &has_more);
        }
    }
    sp_state_load_demo_doc(&st, "MenuDoc.pcraft", 512, 512);
    assert(sp_menus_build_model(&model, &cat, &st) == 1);
    assert(sp_menus_validate_limits(&model) == 1);

    m = sp_menus_find(&model, SP_MID_APPLE);
    assert(m != NULL);
    for (i = 0; i < m->item_count; ++i) {
        if (m->items[i].cmd_id == SP_CMD_ABOUT) found_about = 1;
    }
    assert(found_about == 1);

    m = sp_menus_find(&model, SP_MID_VIEW);
    assert(m != NULL);
    for (i = 0; i < m->item_count; ++i) {
        if (m->items[i].cmd_id == SP_CMD_VIEW_RULERS && m->items[i].key == 'R') {
            found_rulers = 1;
        }
    }
    assert(found_rulers == 1);

    m = sp_menus_find(&model, SP_MID_FILTER);
    assert(m != NULL);
    for (i = 0; i < m->item_count; ++i) {
        if (m->items[i].cmd_id == SP_CMD_FILTER_GALLERY) found_gallery = 1;
    }
    assert(found_gallery == 1);

    m = sp_menus_find(&model, SP_MID_WINDOW);
    assert(m != NULL);
    for (i = 0; i < m->item_count; ++i) {
        if (m->items[i].cmd_id == SP_CMD_WIN_DOCK_COLOR) found_dock[SP_DOCK_COLOR] = 1;
        if (m->items[i].cmd_id == SP_CMD_WIN_DOCK_PROPS) found_dock[SP_DOCK_PROPS] = 1;
        if (m->items[i].cmd_id == SP_CMD_WIN_DOCK_LAYERS) found_dock[SP_DOCK_LAYERS] = 1;
        if (m->items[i].cmd_id == SP_CMD_WIN_DOCK_HISTORY) found_dock[SP_DOCK_HISTORY] = 1;
        if (m->items[i].cmd_id == SP_CMD_WIN_DOCK_NAV) found_dock[SP_DOCK_NAV] = 1;
        if (m->items[i].cmd_id == SP_CMD_WIN_TASK_BAR) found_task_bar = 1;
    }
    for (i = 0; i < (uint32_t)SP_DOCK_COUNT; ++i) {
        assert(found_dock[i] == 1);
    }
    assert(found_task_bar == 1);

    found_type = (sp_menus_find(&model, SP_MID_TYPE) != NULL);
    found_help = (sp_menus_find(&model, SP_MID_HELP) != NULL);
    assert(found_type == 1 && found_help == 1);
}

/* Regression: hybrid_broker.cpp bumps doc_revs on EVERY successful Dispatch (including
   color.sample). Verify Open -> Brush -> Eyedropper -> Hue/Sat -> Color Bal -> Canvas Size
   -> Filter Gallery -> Brush #2 keeps engine_rev synchronized with broker doc_rev. */
static void test_post_eyedropper_broker_rev_sync(void)
{
    static const char *const kOps[] = {
        "open.inspect",
        "paint.stroke",
        "inspect",
        "color.sample",
        "image.adjustments.hueSaturation",
        "image.adjustments.colorBalance",
        "document.canvasSize",
        "filter.gallery.cutout",
        "paint.stroke"
    };
    SpAppState st;
    uint32_t doc_handle = 1u;
    uint32_t broker_rev = 0u;
    uint32_t client_rev = 0u;
    uint32_t req_id = 10u;
    size_t i;

    sp_state_load_demo_doc(&st, "ref-small.pcraft", 512, 512);
    for (i = 0; i < sizeof(kOps) / sizeof(kOps[0]); ++i) {
        const char *op = kOps[i];
        uint32_t expected_rev = (i == 0) ? 0u : client_rev;
        uint32_t reply_d2;

        /* Broker strictly rejects mismatched expected_rev with STALE_REV. */
        if (expected_rev != 0u) {
            assert(expected_rev == broker_rev);
        }
        sp_state_begin_pending(&st, SP_PEND_SUBMIT, req_id, st.doc_rev, 0);

        /* Broker bumps doc_revs on every rc >= 0 Dispatch, including color.sample. */
        reply_d2 = ++broker_rev;

        if (strcmp(op, "color.sample") == 0) {
            static const char kSampleJson[] =
                "{\"x\":82,\"y\":194,\"rgba\":[0.15,0.635,0.835,1.0],\"rgba8\":[38,162,213,255]}";
            uint8_t srgba[4] = {0};
            int sx = 0, sy = 0;
            assert(sp_wire_parse_color_sample(kSampleJson, strlen(kSampleJson),
                                              srgba, &sx, &sy) == 1);
            memcpy(st.sample_rgba, srgba, 4);
            st.has_sample = 1;
            assert(sp_exec_cmd_needs_inspect(op) == 0);
        }

        /* Canonical JOB_REPLY sync path must execute for ALL replies including color.sample. */
        sp_sync_broker_rev(&client_rev, doc_handle, reply_d2);
        assert(sp_state_finish_pending(&st, req_id, st.doc_rev, 1) == 1);
        assert(st.pending_op == SP_PEND_NONE);
        assert(client_rev == broker_rev);
        req_id++;
    }
    assert(client_rev == 9u && broker_rev == 9u);
    assert(st.has_sample == 1 && st.sample_rgba[0] == 38 &&
           st.sample_rgba[1] == 162 && st.sample_rgba[2] == 213);
}

/* Regression: 2x2 tile ring must NEVER swap (256,0) <-> (0,256) when slot 0 is recycled
   within the same TickCount() and broker TILE_FRAME carries tile_seq (not req_id). */
static void test_tile_ring_no_swap_same_tick(void)
{
    SpDocWindow dw;
    SpTileReq t00 = {0,   0,   256, 256};
    SpTileReq t10 = {256, 0,   256, 256};
    SpTileReq t01 = {0,   256, 256, 256};
    SpTileReq out;
    uint32_t sub = 0;
    int32_t gx = -1, gy = -1, sx = 0, sy = 0, cw = 0, ch = 0;

    memset(&dw, 0, sizeof(dw));
    dw.viewport_gen = 7u;
    sp_tile_ring_reset(&dw.inflight);

    /* Push (0,0) -> slot 0 and (256,0) -> slot 1 at the exact same tick (100). */
    assert(sp_tile_ring_push(&dw.inflight, 201u, 7u, 100u, &t00) == 1);
    assert(sp_tile_ring_push(&dw.inflight, 202u, 7u, 100u, &t10) == 1);

    /* (0,0) finishes first, freeing slot 0. */
    assert(sp_tile_ring_peek_oldest(&dw.inflight, 7u, &out, &sub) == 1);
    assert(out.x == 0 && out.y == 0);
    assert(sp_tile_ring_pop_oldest(&dw.inflight, &out, &sub) == 1);
    assert(out.x == 0 && out.y == 0);

    /* (0,256) is pushed into recycled slot 0 in the SAME 16.6ms tick (100). */
    assert(sp_tile_ring_push(&dw.inflight, 203u, 7u, 100u, &t01) == 1);

    /* Next tile frame MUST map to (256,0) (slot 1, earlier submit_seq), NOT (0,256) (slot 0)! */
    assert(sp_tile_ring_peek_oldest(&dw.inflight, 7u, &out, &sub) == 1);
    assert(out.x == 256 && out.y == 0);
    assert(sp_tile_ring_pop_oldest(&dw.inflight, &out, &sub) == 1);
    assert(out.x == 256 && out.y == 0);
    assert(sp_docwin_tile_gworld_rect(&dw, &out, 512, 512, &gx, &gy, &sx, &sy, &cw, &ch) == 1);
    assert(gx == 256 && gy == 0 && cw == 256 && ch == 256);

    /* Final tile frame MUST map to (0,256). */
    assert(sp_tile_ring_peek_oldest(&dw.inflight, 7u, &out, &sub) == 1);
    assert(out.x == 0 && out.y == 256);
    assert(sp_tile_ring_pop_oldest(&dw.inflight, &out, &sub) == 1);
    assert(out.x == 0 && out.y == 256);
    assert(sp_docwin_tile_gworld_rect(&dw, &out, 512, 512, &gx, &gy, &sx, &sy, &cw, &ch) == 1);
    assert(gx == 0 && gy == 256 && cw == 256 && ch == 256);
}

static void test_brush_options_bar_geometry(void)
{
    static const int kWidths[4] = {540, 560, 620, 760};
    SpBrushOptLayout bl;
    const SpBrushOptItem *items[4];
    int prev_end, i, w;

    sp_tools_brush_opt_layout(&bl);
    items[0] = &bl.size;
    items[1] = &bl.hard;
    items[2] = &bl.op;
    items[3] = &bl.flow;

    /* Tool name ("Brush" / "Eraser") uses conservative 8 px/char bold width bound. */
    assert(bl.tool_name_x >= 8);
    assert(bl.tool_name_w >= (int)strlen(sp_tool_name(SP_TOOL_BRUSH)) * 8);
    assert(bl.tool_name_w >= (int)strlen(sp_tool_name(SP_TOOL_ERASER)) * 8);
    prev_end = bl.tool_name_x + bl.tool_name_w;

    for (i = 0; i < 4; ++i) {
        const SpBrushOptItem *it = items[i];
        /* Conservative Classic Geneva 9pt bounds: 7 px/char labels, 8 px/char digits/'%'. */
        assert(it->label_w >= (int)strlen(it->label) * 7);
        assert(it->val_w >= (int)strlen(it->worst_val) * 8);
        assert(it->slider_w >= 40);
        assert(it->label_x > prev_end);
        assert(it->slider_x > it->label_x + it->label_w);
        assert(it->val_x > it->slider_x + it->slider_w);
        prev_end = it->val_x + it->val_w;
    }

    for (w = 0; w < 4; ++w) {
        assert(prev_end + SP_OPT_RIGHT_PAD <= kWidths[w]);
    }
}

static void test_m7_tier_b_tools_and_flyout_groups(void)
{
    SpAppState st;
    int t, g;

    /* Existing Tier A IDs 0..13 and SP_TOOL_COUNT remain unchanged. */
    assert(SP_TOOL_MOVE == 0 && SP_TOOL_ZOOM == 13 && SP_TOOL_COUNT == 14);
    assert(SP_TOOL_ALL_COUNT == 35);

    for (t = 0; t < (int)SP_TOOL_ALL_COUNT; ++t) {
        SpTool tool = (SpTool)t;
        SpToolGroup grp = sp_tool_group_id(tool);
        uint32_t cnt = sp_tool_group_member_count(grp);
        SpTool cur = tool;
        uint32_t step;

        assert(strcmp(sp_tool_name(tool), "Unknown") != 0);
        assert((int)grp >= 0 && grp < SP_TGROUP_COUNT);
        assert(cnt >= 1u && cnt <= 4u);
        for (step = 0u; step < cnt; ++step) {
            cur = sp_tool_cycle_group(cur);
            assert(sp_tool_group_id(cur) == grp);
        }
        /* Cycling cnt times must return cleanly to the original tool. */
        assert(cur == tool);
    }

    for (g = 0; g < (int)SP_TGROUP_COUNT; ++g) {
        SpTool first = sp_tool_group_first((SpToolGroup)g);
        assert(sp_tool_group_id(first) == (SpToolGroup)g);
        assert(strcmp(sp_tool_group_name((SpToolGroup)g), "Unknown") != 0);
    }

    /* Every Tier B tool command dispatches cleanly. */
    sp_state_load_demo_doc(&st, "TierB.pcraft", 512, 512);
    for (t = 0; t < 21; ++t) {
        int cmd = SP_CMD_TOOL_PENCIL + t;
        assert(sp_state_dispatch(&st, cmd) == 1);
        assert(st.active_tool == (SpTool)(SP_TOOL_PENCIL + t));
    }
}

static void test_m7_dock_groups_and_toggles(void)
{
    SpAppState st;
    int g;

    sp_state_load_demo_doc(&st, "Dock.pcraft", 512, 512);
    assert(st.doc_tabs_visible == 1 && st.task_bar_visible == 1);
    assert(st.guides_visible == 1 && st.grid_visible == 0 && st.snap_enabled == 1);

    for (g = 0; g < (int)SP_DOCK_COUNT; ++g) {
        uint32_t cnt = sp_dock_tab_count((SpDockGroup)g);
        uint32_t ti;
        assert(cnt >= 2u && cnt <= 3u);
        assert(sp_dock_group_title((SpDockGroup)g)[0] != '\0');
        for (ti = 0u; ti < cnt; ++ti) {
            assert(sp_dock_tab_label((SpDockGroup)g, ti)[0] != '\0');
            assert(sp_state_set_dock_tab(&st, (SpDockGroup)g, ti) == 1);
            assert(st.dock_active_tab[g] == (uint8_t)ti);
            assert(st.dock_group_open[g] == 1u);
        }
        assert(sp_state_set_dock_tab(&st, (SpDockGroup)g, cnt) == 0);
    }

    assert(sp_state_dispatch(&st, SP_CMD_VIEW_GUIDE_CLEAR) == 0);
    assert(sp_state_dispatch(&st, SP_CMD_VIEW_GUIDE_NEW) == 1 && st.guide_count == 1u);
    assert(sp_state_dispatch(&st, SP_CMD_VIEW_GUIDE_CLEAR) == 1 && st.guide_count == 0u);
    assert(sp_state_dispatch(&st, SP_CMD_VIEW_GRID) == 1 && st.grid_visible == 1);
    assert(sp_state_dispatch(&st, SP_CMD_VIEW_SNAP) == 1 && st.snap_enabled == 0);
    assert(sp_state_dispatch(&st, SP_CMD_VIEW_TASK_BAR) == 1 && st.task_bar_visible == 0);
    assert(sp_state_dispatch(&st, SP_CMD_VIEW_DOC_TABS) == 1 && st.doc_tabs_visible == 0);
}

static void test_m7_layouts_640_800_1152(void)
{
    static const int kSizes[3][2] = {{640, 480}, {800, 600}, {1152, 870}};
    int i;

    for (i = 0; i < 3; ++i) {
        int sw = kSizes[i][0], sh = kSizes[i][1];
        SpLayout l;
        int g, h;
        sp_state_compute_layout(sw, sh, &l);

        /* Doc tabs, doc (incl. title bar when non-compact), and task bar never overlap. */
        assert(l.doc_tab_default_vis == 1 && l.task_bar_default_vis == 1);
        assert(!rects_overlap(l.doc_tab_x, l.doc_tab_y, l.doc_tab_w, l.doc_tab_h,
                              l.doc_x, l.doc_y, l.doc_w, l.doc_h));
        assert(!rects_overlap(l.task_bar_x, l.task_bar_y, l.task_bar_w, l.task_bar_h,
                              l.doc_x, l.doc_y, l.doc_w, l.doc_h));
        assert(!rects_overlap(l.doc_tab_x, l.doc_tab_y, l.doc_tab_w, l.doc_tab_h,
                              l.task_bar_x, l.task_bar_y, l.task_bar_w, l.task_bar_h));
        assert(l.doc_tab_y >= 20 && l.task_bar_y + l.task_bar_h <= sh - 28);

        /* All visible right-dock groups are inside bounds and pairwise non-overlapping. */
        for (g = 0; g < (int)SP_DOCK_COUNT; ++g) {
            if (!l.dock_default_vis[g]) continue;
            assert(l.dock_x[g] >= 0 && l.dock_x[g] + l.dock_w[g] <= sw);
            assert(l.dock_y[g] >= 48 && l.dock_y[g] + l.dock_h[g] <= sh - 28);
            assert(!rects_overlap(l.dock_x[g], l.dock_y[g], l.dock_w[g], l.dock_h[g],
                                  l.doc_x, l.doc_y, l.doc_w, l.doc_h));
            assert(!rects_overlap(l.dock_x[g], l.dock_y[g], l.dock_w[g], l.dock_h[g],
                                  l.doc_tab_x, l.doc_tab_y, l.doc_tab_w, l.doc_tab_h));
            assert(!rects_overlap(l.dock_x[g], l.dock_y[g], l.dock_w[g], l.dock_h[g],
                                  l.task_bar_x, l.task_bar_y, l.task_bar_w, l.task_bar_h));
            for (h = g + 1; h < (int)SP_DOCK_COUNT; ++h) {
                if (!l.dock_default_vis[h]) continue;
                assert(!rects_overlap(l.dock_x[g], l.dock_y[g], l.dock_w[g], l.dock_h[g],
                                      l.dock_x[h], l.dock_y[h], l.dock_w[h], l.dock_h[h]));
            }
        }

        if (sw == 640 && sh == 480) {
            /* Compact mode keeps classic Tools + Layers visible with zero overlap. */
            assert(l.tools_default_vis == 1 && l.layers_default_vis == 1);
            assert(l.dock_default_vis[SP_DOCK_LAYERS] == 1);
            assert(!rects_overlap(l.tools_x, l.tools_y, l.tools_w, l.tools_h,
                                  l.doc_x, l.doc_y, l.doc_w, l.doc_h));
            assert(!rects_overlap(l.layers_x, l.layers_y, l.layers_w, l.layers_h,
                                  l.doc_x, l.doc_y, l.doc_w, l.doc_h));
            assert(!rects_overlap(l.tools_x, l.tools_y, l.tools_w, l.tools_h,
                                  l.layers_x, l.layers_y, l.layers_w, l.layers_h));
        }

        if (sw == 1152 && sh == 870) {
            /* All 5 tabbed right-dock groups visible simultaneously with zero overlap! */
            for (g = 0; g < (int)SP_DOCK_COUNT; ++g) {
                assert(l.dock_default_vis[g] == 1);
            }
        }
    }
}

static void test_m7_thumbnail_budget_math(void)
{
    SpThumbCacheMeta tc;
    uint32_t s;

    sp_thumb_cache_init(&tc, 5u * 1024u * 1024u);
    assert(sp_thumb_cache_within_budget(&tc) == 1);

    /* Reject oversized dims and out-of-range slots. */
    assert(sp_thumb_cache_set_layer(&tc, 0u, 1u, 1u, 33u, 32u) == 0);
    assert(sp_thumb_cache_set_layer(&tc, SP_THUMB_LAYER_MAX_SLOTS, 1u, 1u, 32u, 32u) == 0);
    assert(sp_thumb_cache_set_minimap(&tc, 1u, 65u, 64u) == 0);

    /* Max fill: 16 x 32x32x4 + 64x64x4 = 65536 + 16384 = 81920 bytes <= 6 MiB. */
    for (s = 0u; s < SP_THUMB_LAYER_MAX_SLOTS; ++s) {
        assert(sp_thumb_cache_set_layer(&tc, s, (uint64_t)(s + 1u), 1u, 32u, 32u) == 1);
    }
    assert(sp_thumb_cache_set_minimap(&tc, 1u, 64u, 64u) == 1);
    assert(tc.thumb_bytes == 81920u);
    assert(sp_thumb_cache_total_bytes(&tc) == 5u * 1024u * 1024u + 81920u);
    assert(sp_thumb_cache_within_budget(&tc) == 1);

    /* Reject allocation that would breach 6 MiB cap. */
    sp_thumb_cache_init(&tc, SP_GWORLD_BUDGET_BYTES - 1024u);
    assert(sp_thumb_cache_set_layer(&tc, 0u, 1u, 1u, 32u, 32u) == 0);
    assert(sp_thumb_cache_set_layer(&tc, 0u, 1u, 1u, 16u, 16u) == 1);
    assert(sp_thumb_cache_within_budget(&tc) == 1);

    sp_thumb_cache_invalidate_all(&tc);
    assert(tc.layers[0].dirty == 1u && tc.minimap_dirty == 1u);
}

static void test_m7_inline_rename_and_drag_reorder(void)
{
    SpAppState st;
    uint64_t id0, id1, id2;

    sp_state_load_demo_doc(&st, "RenameDrag.pcraft", 512, 512);
    assert(st.layer_count == 3u);
    id0 = st.layers[0].id;
    id1 = st.layers[1].id;
    id2 = st.layers[2].id;

    /* Inline rename commit + cancel + empty rejection. */
    assert(sp_state_begin_layer_rename(&st, 2u) == 1 && st.rename_active == 1);
    assert(strcmp(st.rename_buf, "TopPattern") == 0);
    assert(sp_state_commit_layer_rename(&st, "") == 0 && st.rename_active == 0);
    assert(strcmp(st.layers[2].name, "TopPattern") == 0);
    assert(sp_state_begin_layer_rename(&st, 2u) == 1);
    assert(sp_state_commit_layer_rename(&st, "HeroLayer") == 1);
    assert(strcmp(st.layers[2].name, "HeroLayer") == 0 && st.dirty == 1);

    /* Drag layer 0 to index 2. */
    assert(sp_state_begin_layer_drag(&st, 0u) == 1);
    assert(sp_state_update_layer_drag(&st, 2) == 1);
    assert(sp_state_commit_layer_drag(&st) == 1);
    assert(st.drag_src_layer == -1 && st.drag_target_idx == -1);
    assert(st.layers[0].id == id1 && st.layers[1].id == id2 && st.layers[2].id == id0);
    assert(st.selected_layer == 2u);

    /* Drag layer 2 back to index 0. */
    assert(sp_state_begin_layer_drag(&st, 2u) == 1);
    assert(sp_state_update_layer_drag(&st, 0) == 1);
    assert(sp_state_commit_layer_drag(&st) == 1);
    assert(st.layers[0].id == id0 && st.layers[1].id == id1 && st.layers[2].id == id2);
}

static void test_m7_run6_fixes_info_dirty_and_sticky_notice(void)
{
    SpAppState st;
    SpInspectInfo info;
    char buf[128];
    uint32_t gen0;

    /* run6 note #1: Canvas Size 512x512 -> 600x512 immediately updates Info & bumps info_gen. */
    sp_state_load_demo_doc(&st, "Run6.pcraft", 512, 512);
    gen0 = st.info_gen;
    assert(sp_state_apply_canvas_size(&st, 600u, 512u) == 1);
    assert(st.doc_w == 600u && st.doc_h == 512u);
    assert(st.info_dirty == 1 && st.info_gen == gen0 + 1u);
    assert(st.thumbs.minimap_dirty == 1u);
    sp_info_format_doc(&st, buf, sizeof(buf));
    assert(strcmp(buf, "600x512  RGBA/8") == 0);
    sp_state_clear_info_dirty(&st);
    assert(st.info_dirty == 0);

    /* Inspect reply also updates dims and flags info_dirty. */
    memset(&info, 0, sizeof(info));
    info.handle = 1u;
    info.width = 640u;
    info.height = 480u;
    info.revision = 5u;
    sp_state_apply_inspect_ex(&st, &info, "Run6.pcraft", 1);
    assert(st.doc_w == 640u && st.doc_h == 480u && st.info_dirty == 1);
    sp_info_format_doc(&st, buf, sizeof(buf));
    assert(strcmp(buf, "640x480  RGBA/8") == 0);

    /* run6 note #2: Non-raster Paint Bucket notice survives idle "Ready" ticks. */
    sp_state_set_status_notice(&st, "Paint Bucket requires a raster layer.", 120u);
    assert(strcmp(st.status, "Paint Bucket requires a raster layer.") == 0);
    sp_state_set_idle_status(&st, "Ready");
    assert(strcmp(st.status, "Paint Bucket requires a raster layer.") == 0);
    sp_state_set_status(&st, "Ready");
    assert(strcmp(st.status, "Paint Bucket requires a raster layer.") == 0);
    sp_state_tick_status(&st, 60u);
    assert(st.status_sticky_ticks == 60u);
    sp_state_set_idle_status(&st, "Ready");
    assert(strcmp(st.status, "Paint Bucket requires a raster layer.") == 0);
    sp_state_tick_status(&st, 60u);
    assert(st.status_sticky_ticks == 0u);
    sp_state_set_idle_status(&st, "Ready");
    assert(strcmp(st.status, "Ready") == 0);
}

static void test_m8_transform_and_edit_encoders(void)
{
    char buf[512];
    uint8_t col[4] = {255, 0, 128, 255};

    /* Free Transform (5) */
    assert(sp_wire_fmt_transform_begin(buf, sizeof(buf), 0u) > 0);
    assert(strcmp(buf, "{\"cmd\":\"transform.begin\",\"params\":{}}") == 0);
    assert(sp_wire_fmt_transform_begin(buf, sizeof(buf), 12u) > 0);
    assert(strcmp(buf, "{\"cmd\":\"transform.begin\",\"params\":{\"layer_id\":12}}") == 0);
    assert(sp_wire_fmt_transform_begin(buf, 16u, 12u) == -1);

    assert(sp_wire_fmt_transform_preview(buf, sizeof(buf),
                                         1.25, 0.75, -15.5, 5.25, -3.5,
                                         -10.0, 22.5, 1, 0) > 0);
    assert(strcmp(buf,
                  "{\"cmd\":\"transform.preview\",\"params\":{"
                  "\"sx\":1.250,\"sy\":0.750,\"angle_deg\":-15.50,"
                  "\"skew_x\":5.25,\"skew_y\":-3.50,"
                  "\"dx\":-10.00,\"dy\":22.50,"
                  "\"flip_h\":true,\"flip_v\":false}}") == 0);
    assert(sp_wire_fmt_transform_preview(buf, 40u, 1.0, 1.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0, 0) == -1);
    assert(sp_wire_fmt_transform_preview(buf, sizeof(buf), 0.0, 1.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0, 0) == -1);
    assert(sp_wire_fmt_transform_preview(buf, sizeof(buf), 1.0, 101.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0, 0) == -1);

    assert(sp_wire_fmt_transform_commit(buf, sizeof(buf)) > 0);
    assert(strcmp(buf, "{\"cmd\":\"transform.commit\",\"params\":{}}") == 0);
    assert(sp_wire_fmt_transform_commit(buf, 12u) == -1);

    assert(sp_wire_fmt_transform_cancel(buf, sizeof(buf)) > 0);
    assert(strcmp(buf, "{\"cmd\":\"transform.cancel\",\"params\":{}}") == 0);
    assert(sp_wire_fmt_transform_cancel(buf, 12u) == -1);

    assert(sp_wire_fmt_transform_apply(buf, sizeof(buf), 0u,
                                       1.0, 1.0, 90.0, 0.0, 0.0, 0.0, 0.0, 0, 1) > 0);
    assert(strstr(buf, "\"cmd\":\"transform.apply\"") != NULL);
    assert(strstr(buf, "\"layer_id\"") == NULL);
    assert(strstr(buf, "\"flip_v\":true") != NULL);
    assert(sp_wire_fmt_transform_apply(buf, sizeof(buf), 42u,
                                       1.5, 2.0, -45.25, 0.0, 0.0, -4.0, 8.0, 0, 0) > 0);
    assert(strcmp(buf,
                  "{\"cmd\":\"transform.apply\",\"params\":{"
                  "\"layer_id\":42,"
                  "\"sx\":1.500,\"sy\":2.000,\"angle_deg\":-45.25,"
                  "\"skew_x\":0.00,\"skew_y\":0.00,"
                  "\"dx\":-4.00,\"dy\":8.00,"
                  "\"flip_h\":false,\"flip_v\":false}}") == 0);

    /* Edit (2): edit.stroke uses m6.rs key "position". */
    assert(sp_wire_fmt_edit_fill(buf, sizeof(buf), 0u, col, 75) > 0);
    assert(strcmp(buf,
                  "{\"cmd\":\"edit.fill\",\"params\":{"
                  "\"color\":[1.000,0.000,0.502,1.000],\"opacity\":0.75}}") == 0);
    assert(sp_wire_fmt_edit_fill(buf, sizeof(buf), 9u, col, 100) > 0);
    assert(strcmp(buf,
                  "{\"cmd\":\"edit.fill\",\"params\":{"
                  "\"layer_id\":9,"
                  "\"color\":[1.000,0.000,0.502,1.000],\"opacity\":1.00}}") == 0);
    assert(sp_wire_fmt_edit_fill(buf, 24u, 9u, col, 100) == -1);
    assert(sp_wire_fmt_edit_fill(buf, sizeof(buf), 9u, NULL, 100) == -1);

    assert(sp_wire_fmt_edit_stroke(buf, sizeof(buf), 0u, 4, col, "inside", 80) > 0);
    assert(strcmp(buf,
                  "{\"cmd\":\"edit.stroke\",\"params\":{"
                  "\"width\":4.0,\"color\":[1.000,0.000,0.502,1.000],"
                  "\"position\":\"inside\",\"opacity\":0.80}}") == 0);
    assert(sp_wire_fmt_edit_stroke(buf, sizeof(buf), 5u, 2, col, NULL, 100) > 0);
    assert(strstr(buf, "\"layer_id\":5,") != NULL);
    assert(strstr(buf, "\"position\":\"center\"") != NULL);
    assert(strstr(buf, "\"location\"") == NULL);
    assert(sp_wire_fmt_edit_stroke(buf, sizeof(buf), 5u, 2, col, "bogus", 100) == -1);
    assert(sp_wire_fmt_edit_stroke(buf, 32u, 5u, 2, col, "outside", 100) == -1);
}

static void test_m8_all_13_retouch_paint_encoders(void)
{
    char buf[1024];
    SpPaintStrokeOpts opts;
    SpAppState st;
    static const float kPts[2][3] = { {-2.5f, 10.25f, 0.8f}, {12.0f, 14.5f, 1.5f} };
    static const char *const kStrokeTools[12] = {
        "paint.pencil", "paint.cloneStamp", "paint.spotHeal", "paint.heal",
        "paint.dodge", "paint.burn", "paint.sponge", "paint.blurBrush",
        "paint.sharpenBrush", "paint.smudge", "paint.bgErase", "paint.colorReplace"
    };
    size_t i;

    sp_state_init(&st);
    st.brush_size = 16;
    st.brush_hardness = 60;
    st.brush_opacity = 90;
    st.brush_flow = 80;
    st.retouch_strength = 45;
    st.retouch_range = 2;
    st.sponge_mode = 1;
    st.clone_src_set = 1;
    st.clone_src_x = -8;
    st.clone_src_y = 32;
    st.clone_aligned = 1;
    sp_paint_stroke_opts_from_state(&st, 0u, &opts);

    /* Negative coords formatted cleanly, pressure clamped to 1.00. */
    for (i = 0; i < 12u; ++i) {
        opts.layer_id = 0u;
        assert(sp_wire_fmt_paint_tool_stroke(buf, sizeof(buf), kStrokeTools[i],
                                             &opts, kPts, 2u) > 0);
        assert(strstr(buf, kStrokeTools[i]) != NULL);
        assert(strstr(buf, "\"layer_id\"") == NULL);
        assert(strstr(buf, "\"points\":[[-2.50,10.25,0.80],[12.00,14.50,1.00]]") != NULL);
        assert(sp_wire_fmt_paint_tool_stroke(buf, 40u, kStrokeTools[i],
                                             &opts, kPts, 2u) == -1);

        opts.layer_id = 77u;
        assert(sp_wire_fmt_paint_tool_stroke(buf, sizeof(buf), kStrokeTools[i],
                                             &opts, kPts, 1u) > 0);
        assert(strstr(buf, "\"layer_id\":77,") != NULL);
    }

    /* Tool-specific exact keys matching m6.rs verbatim. */
    opts.layer_id = 3u;
    assert(sp_wire_fmt_paint_tool_stroke(buf, sizeof(buf), "paint.pencil", &opts, kPts, 1u) > 0);
    assert(strstr(buf, "\"color\":[") != NULL);
    assert(strstr(buf, "\"square\":false") != NULL);
    assert(strstr(buf, "\"hardness\"") == NULL);

    assert(sp_wire_fmt_paint_tool_stroke(buf, sizeof(buf), "paint.cloneStamp", &opts, kPts, 1u) > 0);
    assert(strstr(buf, "\"source_x\":-8.0,\"source_y\":32.0,\"aligned\":true") != NULL);
    opts.has_source = 0;
    assert(sp_wire_fmt_paint_tool_stroke(buf, sizeof(buf), "paint.cloneStamp", &opts, kPts, 1u) == -1);

    /* paint.heal accepts omitted source_x/source_y cleanly. */
    assert(sp_wire_fmt_paint_tool_stroke(buf, sizeof(buf), "paint.heal", &opts, kPts, 1u) > 0);
    assert(strstr(buf, "\"source_x\"") == NULL);
    opts.has_source = 1;
    assert(sp_wire_fmt_paint_tool_stroke(buf, sizeof(buf), "paint.heal", &opts, kPts, 1u) > 0);
    assert(strstr(buf, "\"source_x\":-8.0,\"source_y\":32.0") != NULL);

    assert(sp_wire_fmt_paint_tool_stroke(buf, sizeof(buf), "paint.dodge", &opts, kPts, 1u) > 0);
    assert(strstr(buf, "\"range\":\"highlights\",\"exposure\":0.45,\"protect_tones\":true") != NULL);
    opts.range = 0;
    assert(sp_wire_fmt_paint_tool_stroke(buf, sizeof(buf), "paint.burn", &opts, kPts, 1u) > 0);
    assert(strstr(buf, "\"range\":\"shadows\",\"exposure\":0.45") != NULL);

    assert(sp_wire_fmt_paint_tool_stroke(buf, sizeof(buf), "paint.sponge", &opts, kPts, 1u) > 0);
    assert(strstr(buf, "\"mode\":\"saturate\",\"vibrance\":true") != NULL);
    opts.sponge_mode = 0;
    assert(sp_wire_fmt_paint_tool_stroke(buf, sizeof(buf), "paint.sponge", &opts, kPts, 1u) > 0);
    assert(strstr(buf, "\"mode\":\"desaturate\",\"vibrance\":true") != NULL);

    assert(sp_wire_fmt_paint_tool_stroke(buf, sizeof(buf), "paint.blurBrush", &opts, kPts, 1u) > 0);
    assert(strstr(buf, "\"strength\":0.45") != NULL);
    assert(sp_wire_fmt_paint_tool_stroke(buf, sizeof(buf), "paint.sharpenBrush", &opts, kPts, 1u) > 0);
    assert(strstr(buf, "\"strength\":0.45") != NULL);
    assert(sp_wire_fmt_paint_tool_stroke(buf, sizeof(buf), "paint.smudge", &opts, kPts, 1u) > 0);
    assert(strstr(buf, "\"strength\":0.45") != NULL);

    opts.tolerance_pct = 25;
    opts.contiguous = 0;
    opts.protect_fg = 1;
    assert(sp_wire_fmt_paint_tool_stroke(buf, sizeof(buf), "paint.bgErase", &opts, kPts, 1u) > 0);
    assert(strstr(buf, "\"tolerance\":0.25,\"sampling\":\"continuous\",\"limits\":\"discontiguous\",\"protect_foreground\":true") != NULL);
    assert(strstr(buf, "\"foreground\":[") != NULL && strstr(buf, "\"background\":[") != NULL);

    opts.anti_alias = 1;
    assert(sp_wire_fmt_paint_tool_stroke(buf, sizeof(buf), "paint.colorReplace", &opts, kPts, 1u) > 0);
    assert(strstr(buf, "\"mode\":\"color\",\"sampling\":\"continuous\",\"limits\":\"discontiguous\",\"tolerance\":0.25,\"anti_alias\":true") != NULL);

    /* Reject unknown command and empty points. */
    assert(sp_wire_fmt_paint_tool_stroke(buf, sizeof(buf), "paint.unknown", &opts, kPts, 1u) == -1);
    assert(sp_wire_fmt_paint_tool_stroke(buf, sizeof(buf), "paint.pencil", &opts, kPts, 0u) == -1);

    /* 13th tool: paint.magicErase (point click, tolerance 0..255). */
    assert(sp_wire_fmt_paint_magic_erase(buf, sizeof(buf), 0u, 15, 20, 32, 1, 1, 100) > 0);
    assert(strcmp(buf,
                  "{\"cmd\":\"paint.magicErase\",\"params\":{"
                  "\"x\":15,\"y\":20,\"tolerance\":32.0,"
                  "\"contiguous\":true,\"anti_alias\":true,\"opacity\":1.00}}") == 0);
    assert(sp_wire_fmt_paint_magic_erase(buf, sizeof(buf), 11u, 15, 20, 300, 0, 0, 50) > 0);
    assert(strcmp(buf,
                  "{\"cmd\":\"paint.magicErase\",\"params\":{"
                  "\"layer_id\":11,"
                  "\"x\":15,\"y\":20,\"tolerance\":255.0,"
                  "\"contiguous\":false,\"anti_alias\":false,\"opacity\":0.50}}") == 0);
    assert(sp_wire_fmt_paint_magic_erase(buf, 20u, 11u, 15, 20, 32, 1, 1, 100) == -1);
}

static void test_m8_selection_guides_grid_and_state(void)
{
    char buf[512];
    static const float kQPts[2][2] = { {10.5f, 20.0f}, {30.25f, 40.75f} };
    SpAppState st;
    uint32_t i;

    /* Selection (3) */
    assert(sp_wire_fmt_select_single_row(buf, sizeof(buf), 120, NULL) > 0);
    assert(strcmp(buf, "{\"cmd\":\"select.singleRow\",\"params\":{\"y\":120,\"mode\":\"replace\"}}") == 0);
    assert(sp_wire_fmt_select_single_row(buf, sizeof(buf), 120, "add") > 0);
    assert(strstr(buf, "\"mode\":\"add\"") != NULL);
    assert(sp_wire_fmt_select_single_row(buf, sizeof(buf), 120, "invalid") == -1);
    assert(sp_wire_fmt_select_single_row(buf, 16u, 120, "replace") == -1);

    assert(sp_wire_fmt_select_single_col(buf, sizeof(buf), 64, "subtract") > 0);
    assert(strcmp(buf, "{\"cmd\":\"select.singleCol\",\"params\":{\"x\":64,\"mode\":\"subtract\"}}") == 0);
    assert(sp_wire_fmt_select_single_col(buf, sizeof(buf), 64, "invalid") == -1);

    assert(sp_wire_fmt_select_quick(buf, sizeof(buf), 24, "intersect", kQPts, 2u) > 0);
    assert(strcmp(buf,
                  "{\"cmd\":\"select.quickSelect\",\"params\":{"
                  "\"size\":24.0,\"mode\":\"intersect\","
                  "\"points\":[[10.50,20.00],[30.25,40.75]]}}") == 0);
    assert(sp_wire_fmt_select_quick(buf, sizeof(buf), 24, "replace", kQPts, 0u) == -1);
    assert(sp_wire_fmt_select_quick(buf, 32u, 24, "replace", kQPts, 2u) == -1);

    /* Guides & Grid (4) */
    assert(sp_wire_fmt_guide_add(buf, sizeof(buf), "h", 128.5) > 0);
    assert(strcmp(buf, "{\"cmd\":\"guide.add\",\"params\":{\"axis\":\"h\",\"pos\":128.50}}") == 0);
    assert(sp_wire_fmt_guide_add(buf, sizeof(buf), "v", -4.25) > 0);
    assert(strcmp(buf, "{\"cmd\":\"guide.add\",\"params\":{\"axis\":\"v\",\"pos\":-4.25}}") == 0);
    assert(sp_wire_fmt_guide_add(buf, sizeof(buf), "z", 10.0) == -1);
    assert(sp_wire_fmt_guide_add(buf, 16u, "h", 10.0) == -1);

    assert(sp_wire_fmt_guide_remove(buf, sizeof(buf), "h", 2, 0.0) > 0);
    assert(strcmp(buf, "{\"cmd\":\"guide.remove\",\"params\":{\"axis\":\"h\",\"index\":2}}") == 0);
    assert(sp_wire_fmt_guide_remove(buf, sizeof(buf), "v", -1, 200.5) > 0);
    assert(strcmp(buf, "{\"cmd\":\"guide.remove\",\"params\":{\"axis\":\"v\",\"pos\":200.50}}") == 0);
    assert(sp_wire_fmt_guide_remove(buf, sizeof(buf), "x", 0, 0.0) == -1);

    assert(sp_wire_fmt_guide_clear(buf, sizeof(buf)) > 0);
    assert(strcmp(buf, "{\"cmd\":\"guide.clear\",\"params\":{}}") == 0);
    assert(sp_wire_fmt_guide_clear(buf, 12u) == -1);

    assert(sp_wire_fmt_grid_set(buf, sizeof(buf), 1, 32.0, 64.0, 4) > 0);
    assert(strcmp(buf,
                  "{\"cmd\":\"grid.set\",\"params\":{"
                  "\"enabled\":true,\"step_x\":32.00,\"step_y\":64.00,\"subdivisions\":4}}") == 0);
    assert(sp_wire_fmt_grid_set(buf, sizeof(buf), 0, 0.0, 32.0, 4) == -1);
    assert(sp_wire_fmt_grid_set(buf, 20u, 1, 32.0, 32.0, 4) == -1);

    /* SpAppState M8 defaults, reset_transform, and bounded polygon lasso accumulator. */
    sp_state_init(&st);
    assert(st.transform_active == 0);
    assert(st.tx_sx_pct == 100 && st.tx_sy_pct == 100);
    assert(st.tx_angle_tenth_deg == 0 && st.tx_dx == 0 && st.tx_dy == 0);
    assert(st.tx_flip_h == 0 && st.tx_flip_v == 0);
    assert(st.clone_src_set == 0 && st.clone_aligned == 1);
    assert(st.retouch_strength == 50 && st.retouch_range == 1 && st.sponge_mode == 0);
    assert(st.grid_step == 32 && st.grid_subdiv == 4);
    assert(sp_state_poly_count(&st) == 0u);

    st.transform_active = 1;
    st.tx_sx_pct = 150;
    st.tx_sy_pct = 80;
    st.tx_angle_tenth_deg = -225;
    st.tx_dx = 12;
    st.tx_dy = -6;
    st.tx_flip_h = 1;
    st.tx_flip_v = 1;
    sp_state_reset_transform(&st);
    assert(st.transform_active == 0 && st.tx_sx_pct == 100 && st.tx_sy_pct == 100);
    assert(st.tx_angle_tenth_deg == 0 && st.tx_dx == 0 && st.tx_dy == 0);
    assert(st.tx_flip_h == 0 && st.tx_flip_v == 0);

    for (i = 0u; i < SP_MAX_POLY_LASSO_PTS; ++i) {
        assert(sp_state_poly_add(&st, (int)i, (int)(i * 2u)) == 1);
    }
    assert(sp_state_poly_count(&st) == SP_MAX_POLY_LASSO_PTS);
    assert(sp_state_poly_add(&st, 999, 999) == 0);
    assert(sp_state_poly_count(&st) == SP_MAX_POLY_LASSO_PTS);
    assert(st.poly_pts[63][0] == 63 && st.poly_pts[63][1] == 126);
    sp_state_poly_reset(&st);
    assert(sp_state_poly_count(&st) == 0u);
}

static void test_layers_history_visible_rows(void)
{
    int vis, max_top;

    /* layers_h=216: list_top=76 (58+18), list_bot=186 (216-30) -> 4 visible rows. */
    vis = sp_layers_visible_rows(SP_LAYERS_LIST_TOP + 18, 216 - 30, SP_LAYERS_ROW_H);
    assert(vis == 4);
    max_top = (5 > vis) ? (5 - vis) : 0;
    assert(max_top == 1);

    /* layers_h=256: list_top=76, list_bot=226 (256-30) -> 6 visible rows. */
    vis = sp_layers_visible_rows(SP_LAYERS_LIST_TOP + 18, 256 - 30, SP_LAYERS_ROW_H);
    assert(vis == 6);
    assert(((5 > vis) ? (5 - vis) : 0) == 0);
    assert(((8 > vis) ? (8 - vis) : 0) == 2);

    /* history_h=156: list_top=42 (24+18), list_bot=148 (156-8) -> 5 visible rows. */
    vis = sp_layers_visible_rows(SP_HISTORY_LIST_TOP + 18, 156 - 8, SP_HISTORY_ROW_H);
    assert(vis == 5);

    /* history_h=192: list_top=42, list_bot=184 (192-8) -> 7 visible rows. */
    vis = sp_layers_visible_rows(SP_HISTORY_LIST_TOP + 18, 192 - 8, SP_HISTORY_ROW_H);
    assert(vis == 7);

    /* Degenerate bounds clamp cleanly to >= 1 row. */
    assert(sp_layers_visible_rows(100, 100, SP_LAYERS_ROW_H) == 1);
    assert(sp_layers_visible_rows(100, 200, 0) == 1);
}

int main(void)
{
    test_layers_history_insets_and_mask_hit();
    test_layers_history_visible_rows();
    test_color_and_swatches();
    test_info_and_tool_options_all_14_tools();
    test_brush_options_bar_geometry();
    test_rulers_zoom_and_shortcuts();
    test_engine_wire_encoding();
    test_post_eyedropper_broker_rev_sync();
    test_tile_ring_no_swap_same_tick();
    test_layouts_no_overlap();
    test_menus_m5_items_and_limits();
    test_m7_tier_b_tools_and_flyout_groups();
    test_m7_dock_groups_and_toggles();
    test_m7_layouts_640_800_1152();
    test_m7_thumbnail_budget_math();
    test_m7_inline_rename_and_drag_reorder();
    test_m7_run6_fixes_info_dirty_and_sticky_notice();
    test_m8_transform_and_edit_encoders();
    test_m8_all_13_retouch_paint_encoders();
    test_m8_selection_guides_grid_and_state();
    printf("PASS: test_sheepphoto_m5_workspace\n");
    return 0;
}
