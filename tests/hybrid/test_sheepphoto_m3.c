#include "sp_curves.h"
#include "sp_dialog.h"
#include "sp_docwin.h"
#include "sp_layers_ui.h"
#include "sp_levels.h"
#include "sp_menus.h"
#include "sp_state.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void build_hist_json(char *out, size_t cap,
                            const uint64_t r[256], const uint64_t g[256],
                            const uint64_t b[256], const uint64_t luma[256],
                            uint64_t samples)
{
    static const char *const kNames[4] = {"r", "g", "b", "luma"};
    const uint64_t *arrs[4] = {r, g, b, luma};
    size_t pos = 0;
    int ch, i;
    char nbuf[24];
    pos += (size_t)snprintf(out + pos, cap - pos, "{");
    for (ch = 0; ch < 4; ++ch) {
        pos += (size_t)snprintf(out + pos, cap - pos, "%s\"%s\":[", (ch > 0) ? "," : "", kNames[ch]);
        for (i = 0; i < 256; ++i) {
            sp_fmt_u64(nbuf, arrs[ch][i]);
            pos += (size_t)snprintf(out + pos, cap - pos, "%s%s", (i > 0) ? "," : "", nbuf);
        }
        out[pos++] = ']';
    }
    sp_fmt_u64(nbuf, samples);
    pos += (size_t)snprintf(out + pos, cap - pos, ",\"samples\":%s,\"transparent\":0}", nbuf);
    out[pos] = '\0';
}

static void test_levels_hist_auto_and_json(void)
{
    SpLevelsModel lm;
    SpLevelsHistogram h;
    uint64_t r[256], g[256], b[256], luma[256];
    char hjson[8192];
    char out[768];
    int i;

    memset(r, 0, sizeof(r));
    memset(g, 0, sizeof(g));
    memset(b, 0, sizeof(b));
    memset(luma, 0, sizeof(luma));
    /* Populate 1000 samples with 0.5% tails (clip = 5 samples):
       low tail: 4 @ 10, 2 @ 24 => inBlack == 24
       mid: 988 @ 128
       high tail: 2 @ 230, 4 @ 248 => inWhite == 230 */
    luma[10] = 4;  luma[24] = 2;
    luma[128] = 988;
    luma[230] = 2; luma[248] = 4;
    r[20] = 10; r[200] = 990;
    g[50] = 500; g[180] = 500;
    b[0] = 1000;

    build_hist_json(hjson, sizeof(hjson), r, g, b, luma, 1000u);
    assert(sp_levels_parse_histogram(hjson, strlen(hjson), &h) == 1);
    assert(h.valid == 1 && h.samples == 1000u);
    assert(h.luma[24] == 2u && h.luma[128] == 988u && h.luma[230] == 2u);
    assert(h.r[200] == 990u && h.g[50] == 500u && h.b[0] == 1000u);

    sp_levels_init(&lm);
    lm.hist = h;
    sp_levels_auto(&lm);
    assert(lm.ch[0].in_black == 24);
    assert(lm.ch[0].in_white == 230);
    assert(lm.ch[0].gamma == 1.0f);
    assert(lm.ch[0].out_black == 0 && lm.ch[0].out_white == 255);

    /* Clamping invariants */
    lm.ch[0].in_black = 255;
    lm.ch[0].in_white = 10;
    lm.ch[0].gamma = 0.01f;
    lm.ch[0].out_black = -5;
    lm.ch[0].out_white = 300;
    sp_levels_clamp_channel(&lm.ch[0]);
    assert(lm.ch[0].in_black < lm.ch[0].in_white);
    assert(lm.ch[0].in_black == 253 && lm.ch[0].in_white == 255);
    assert(lm.ch[0].gamma >= 0.10f && lm.ch[0].gamma <= 9.99f);
    assert(lm.ch[0].out_black == 0 && lm.ch[0].out_white == 255);

    /* JSON encoding (exact adjust.rs contract, zero %f/%llu). */
    sp_levels_init(&lm);
    lm.ch[0].in_black = 12;
    lm.ch[0].in_white = 240;
    lm.ch[0].gamma = 1.25f;
    lm.ch[0].out_black = 4;
    lm.ch[0].out_white = 250;
    lm.ch[1].in_black = 8;
    assert(sp_levels_encode_exec_json(&lm, out, sizeof(out)) > 0);
    assert(strstr(out, "\"cmd\":\"image.adjustments.levels\"") != NULL);
    assert(strstr(out, "\"inBlack\":12,\"inWhite\":240,\"gamma\":1.25,\"outBlack\":4,\"outWhite\":250") != NULL);
    assert(strstr(out, "\"red\":{\"inBlack\":8,\"inWhite\":255") != NULL);
    assert(strstr(out, "\"green\"") == NULL);

    assert(sp_levels_encode_preview_json(&lm, out, sizeof(out)) > 0);
    assert(strstr(out, "\"cmd\":\"preview.set\"") != NULL);
    assert(strstr(out, "\"cmd\":\"image.adjustments.levels\"") != NULL);

    /* Check gamma slider live feedback procID. */
    assert(SP_CTRL_SLIDER == 50);

    for (i = 0; i < 256; ++i) luma[i] = 0;
    luma[128] = 100;
    sp_levels_auto_channel(luma, 100, &lm.ch[2]);
    assert(lm.ch[2].in_black < lm.ch[2].in_white);
    printf("  [PASS] test_levels_hist_auto_and_json\n");
}

static void test_curves_spline_points_and_json(void)
{
    SpCurvesModel cm;
    uint8_t lut[256];
    char out[1024];
    int i, idx;

    sp_curves_init(&cm);
    assert(sp_curves_channel_is_identity(&cm.ch[0]));
    sp_curves_build_lut(&cm.ch[0], lut);
    assert(lut[0] == 0 && lut[128] == 128 && lut[255] == 255);

    /* Add S-curve interior points in arbitrary order; must stay sorted by x. */
    idx = sp_curves_add_point(&cm.ch[0], 192, 224);
    assert(idx == 1);
    idx = sp_curves_add_point(&cm.ch[0], 64, 32);
    assert(idx == 1);
    assert(cm.ch[0].count == 4u);
    assert(cm.ch[0].pts[1].x == 64 && cm.ch[0].pts[2].x == 192);

    /* Monotone Hermite spline must pass through control points and stay monotonic/clamped. */
    sp_curves_build_lut(&cm.ch[0], lut);
    assert(lut[0] == 0 && lut[64] == 32 && lut[192] == 224 && lut[255] == 255);
    for (i = 1; i < 256; ++i) {
        assert(lut[i] >= lut[i - 1]);
    }

    /* Moving endpoints keeps x=0 / x=255 pinned; interior stays strictly between neighbors. */
    assert(sp_curves_move_point(&cm.ch[0], 0, 50, 10) == 1);
    assert(cm.ch[0].pts[0].x == 0 && cm.ch[0].pts[0].y == 10);
    assert(sp_curves_move_point(&cm.ch[0], 3, 200, 245) == 1);
    assert(cm.ch[0].pts[3].x == 255 && cm.ch[0].pts[3].y == 245);
    assert(sp_curves_move_point(&cm.ch[0], 1, 250, 40) == 1);
    assert(cm.ch[0].pts[1].x == 191 && cm.ch[0].pts[1].y == 40);

    /* Cannot delete endpoints; can delete interior point. */
    assert(sp_curves_delete_point(&cm.ch[0], 0) == 0);
    assert(sp_curves_delete_point(&cm.ch[0], 3) == 0);
    assert(sp_curves_delete_point(&cm.ch[0], 1) == 1);
    assert(cm.ch[0].count == 3u);

    /* Hit testing on 192x192 grid. */
    assert(sp_curves_hit_point(&cm.ch[0], 49, 60, 192, 49, 60 + 192 - (10 * 192) / 255, 6) == 0);

    /* Cap at 16 points per channel. */
    sp_curves_reset_channel(&cm, 0);
    for (i = 1; i < 20; ++i) {
        (void)sp_curves_add_point(&cm.ch[0], i * 10, i * 10);
    }
    assert(cm.ch[0].count == SP_CURVES_MAX_POINTS);

    /* Exact JSON encoding matching adjust.rs */
    sp_curves_init(&cm);
    (void)sp_curves_add_point(&cm.ch[0], 128, 160);
    (void)sp_curves_add_point(&cm.ch[3], 100, 140);
    assert(sp_curves_encode_exec_json(&cm, out, sizeof(out)) > 0);
    assert(strstr(out, "\"cmd\":\"image.adjustments.curves\"") != NULL);
    assert(strstr(out, "\"points\":[[0,0],[128,160],[255,255]]") != NULL);
    assert(strstr(out, "\"blue\":[[0,0],[100,140],[255,255]]") != NULL);
    assert(strstr(out, "\"red\"") == NULL);
    assert(sp_curves_encode_preview_json(&cm, out, sizeof(out)) > 0);
    assert(strstr(out, "\"cmd\":\"preview.set\"") != NULL);

    /* Steep step curve must remain strictly monotonic under Fritsch-Carlson clamp. */
    sp_curves_init(&cm);
    (void)sp_curves_add_point(&cm.ch[0], 120, 0);
    (void)sp_curves_add_point(&cm.ch[0], 125, 255);
    sp_curves_build_lut(&cm.ch[0], lut);
    for (i = 1; i < 256; ++i) {
        assert(lut[i] >= lut[i - 1]);
    }
    printf("  [PASS] test_curves_spline_points_and_json\n");
}

static void test_selection_lasso_and_crop(void)
{
    int raw[300][2];
    int simp[SP_MAX_LASSO_POINTS][2];
    size_t n;
    char out[4096];
    int rx, ry, rw, rh;
    SpDocWindow dw;
    SpCropState crop;

    /* Lasso simplification & strict doc-bounds clamping. */
    for (int i = 0; i < 300; ++i) {
        raw[i][0] = i * 3 - 50;
        raw[i][1] = (i % 120) - 20;
    }
    n = sp_lasso_simplify(raw, 300, 640, 480, simp, SP_MAX_LASSO_POINTS);
    assert(n >= 3u && n <= SP_MAX_LASSO_POINTS);
    assert(simp[0][0] == 0 && simp[0][1] == 0);
    for (size_t i = 0; i < n; ++i) {
        assert(simp[i][0] >= 0 && simp[i][0] <= 640);
        assert(simp[i][1] >= 0 && simp[i][1] <= 480);
    }
    assert(sp_wire_fmt_select_lasso(out, sizeof(out), simp, n, 1) > 0);
    assert(strstr(out, "\"cmd\":\"select.lasso\"") != NULL);
    assert(strstr(out, "\"anti_alias\":true") != NULL);
    assert(strstr(out, "\"points\":[") != NULL);

    /* Rect normalization clamps cleanly & guarantees >= 1x1. */
    assert(sp_normalize_doc_rect(500, 400, -10, 700, 640, 480, &rx, &ry, &rw, &rh) == 1);
    assert(rx == 0 && ry == 400 && rw == 500 && rh == 80);
    assert(sp_normalize_doc_rect(100, 100, 100, 100, 640, 480, &rx, &ry, &rw, &rh) == 1);
    assert(rw == 1 && rh == 1);

    /* Crop 8-handle hit testing & constrained drag. */
    memset(&dw, 0, sizeof(dw));
    dw.zoom_pct = 100;
    dw.scroll_x = 0;
    dw.scroll_y = 0;
    crop.active = 1;
    crop.x0 = 100; crop.y0 = 80;
    crop.x1 = 300; crop.y1 = 240;
    assert(sp_crop_hit_handle(&crop, &dw, 100, 80)  == SP_CROP_NW);
    assert(sp_crop_hit_handle(&crop, &dw, 200, 80)  == SP_CROP_N);
    assert(sp_crop_hit_handle(&crop, &dw, 300, 80)  == SP_CROP_NE);
    assert(sp_crop_hit_handle(&crop, &dw, 300, 160) == SP_CROP_E);
    assert(sp_crop_hit_handle(&crop, &dw, 300, 240) == SP_CROP_SE);
    assert(sp_crop_hit_handle(&crop, &dw, 200, 240) == SP_CROP_S);
    assert(sp_crop_hit_handle(&crop, &dw, 100, 240) == SP_CROP_SW);
    assert(sp_crop_hit_handle(&crop, &dw, 100, 160) == SP_CROP_W);
    assert(sp_crop_hit_handle(&crop, &dw, 200, 160) == SP_CROP_MOVE);
    assert(sp_crop_hit_handle(&crop, &dw, 50,  50)  == SP_CROP_NONE);

    sp_crop_drag(&crop, SP_CROP_MOVE, 500, 500, 640, 480);
    assert(crop.x1 == 640 && crop.y1 == 480 && (crop.x1 - crop.x0) == 200 && (crop.y1 - crop.y0) == 160);
    sp_crop_drag(&crop, SP_CROP_SE, -500, -500, 640, 480);
    assert(crop.x1 - crop.x0 == 1 && crop.y1 - crop.y0 == 1);

    assert(sp_crop_fmt_exec(&crop, out, sizeof(out)) > 0);
    assert(strcmp(out, "{\"cmd\":\"document.crop\",\"params\":{\"x\":440,\"y\":320,\"w\":1,\"h\":1}}") == 0);
    printf("  [PASS] test_selection_lasso_and_crop\n");
}

static void test_text_dlg_validation_and_json(void)
{
    SpTextDlgModel tm;
    uint8_t col[4] = {255, 0, 128, 255};
    char out[1024];

    assert(sp_text_validate_input("Hello\nWorld\t!") == 1);
    assert(sp_text_validate_input("Bad\x07" "Bell") == 0);
    assert(sp_text_validate_input("Bad\x7F" "Del") == 0);

    sp_text_dlg_init(&tm, 0, 0u, 120.5f, 80.0f, col);
    assert(sp_text_dlg_encode_exec_json(&tm, out, sizeof(out)) > 0);
    assert(strstr(out, "\"cmd\":\"layer.addText\"") != NULL);
    assert(strstr(out, "\"text\":\"Hello Mac OS 9\"") != NULL);
    assert(strstr(out, "\"size\":36,\"weight\":400,\"align\":\"left\"") != NULL);
    assert(strstr(out, "\"x\":120.5,\"y\":80.0") != NULL);

    sp_text_dlg_init(&tm, 1, 42u, 10.0f, 20.0f, col);
    snprintf(tm.text, sizeof(tm.text), "Updated \"Quote\"");
    tm.weight = 700;
    tm.align = 1;
    assert(sp_text_dlg_encode_exec_json(&tm, out, sizeof(out)) > 0);
    assert(strstr(out, "\"cmd\":\"layer.editText\"") != NULL);
    assert(strstr(out, "\"layer_id\":42") != NULL);
    assert(strstr(out, "\"weight\":700,\"align\":\"center\"") != NULL);
    assert(strstr(out, "Updated \\\"Quote\\\"") != NULL);
    printf("  [PASS] test_text_dlg_validation_and_json\n");
}

static void test_multidoc_gworld_budget_and_window_menu(void)
{
    SpDocWindow docs[SP_DOCWIN_MAX_DOCS];
    SpMenuModel mm;
    SpAppState st;
    const char *titles[4] = {"A.pcraft", "B.pcraft", "C.pcraft", "D.pcraft"};
    int slots[4] = {0, 1, 2, 3};
    const SpMenuDef *wm;
    uint32_t i;

    memset(docs, 0, sizeof(docs));
    for (i = 0; i < 4u; ++i) {
        docs[i].active = 1;
        docs[i].gw_bytes = 2u * 1024u * 1024u; /* 2 MiB each */
        docs[i].last_active_seq = i + 1u;
    }
    /* Total is 8 MiB, budget is 6 MiB: oldest inactive doc MUST be slot 0. */
    assert(sp_docwin_plan_gworld_evict(docs, 4u, 3u, 0u, SP_MAX_TOTAL_GWORLD_BYTES) == 0);
    /* If slot 0 is the active doc, evict oldest inactive (slot 1). */
    assert(sp_docwin_plan_gworld_evict(docs, 4u, 0u, 0u, SP_MAX_TOTAL_GWORLD_BYTES) == 1);
    /* Drop slot 0; total is 6 MiB <= 6 MiB -> no eviction needed. */
    docs[0].gw_bytes = 0u;
    assert(sp_docwin_plan_gworld_evict(docs, 4u, 3u, 0u, SP_MAX_TOTAL_GWORLD_BYTES) == -1);
    /* Adding 1 MiB forces eviction of slot 1. */
    assert(sp_docwin_plan_gworld_evict(docs, 4u, 3u, 1024u * 1024u, SP_MAX_TOTAL_GWORLD_BYTES) == 1);

    sp_state_load_demo_doc(&st, "A.pcraft", 512, 512);
    assert(sp_menus_build_model_ex(&mm, NULL, &st, titles, slots, 4u, 2) == 1);
    assert(sp_menus_validate_limits(&mm) == 1);
    wm = sp_menus_find(&mm, SP_MID_WINDOW);
    assert(wm != NULL && wm->item_count <= SP_MENU_MAX_ITEMS);
    {
        int found = 0;
        for (i = 0; i < wm->item_count; ++i) {
            if (wm->items[i].cmd_id >= SP_CMD_WIN_DOC_BASE &&
                wm->items[i].cmd_id < SP_CMD_WIN_DOC_BASE + 4) {
                found++;
            }
        }
        assert(found == 4);
    }
    printf("  [PASS] test_multidoc_gworld_budget_and_window_menu\n");
}

static int rects_overlap(int ax, int ay, int aw, int ah,
                         int bx, int by, int bw, int bh)
{
    return (ax < bx + bw && bx < ax + aw && ay < by + bh && by < ay + ah);
}

static void test_m2_live_fixes(void)
{
    char mac[64];
    char stem[64];
    static const int kRes[3][2] = {{800, 600}, {1024, 768}, {1200, 720}};
    int i, row = 0, is_eye = 0;

    /* 1. UTF-8 -> MacRoman ellipsis, smart punctuation & malformed lead-byte safety. */
    assert(sp_utf8_to_macroman("Levels\xE2\x80\xA6", mac, sizeof(mac)) == 7u);
    assert((unsigned char)mac[6] == 0xC9u && mac[7] == '\0');
    assert(sp_utf8_to_macroman("\xE2\x80\x9CHi\xE2\x80\x9D", mac, sizeof(mac)) == 4u);
    assert((unsigned char)mac[0] == 0xD2u && (unsigned char)mac[3] == 0xD3u);
    assert(sp_utf8_to_macroman("90\xC2\xB0", mac, sizeof(mac)) == 3u);
    assert((unsigned char)mac[2] == 0xA1u);
    assert(sp_utf8_to_macroman("\xE2" "A", mac, sizeof(mac)) == 2u);
    assert(strcmp(mac, "?A") == 0);
    assert(sp_utf8_to_macroman("\xC3" "B", mac, sizeof(mac)) == 2u);
    assert(strcmp(mac, "?B") == 0);

    /* 2. Extension stripping before -copy.pcraft / export suffixes. */
    sp_strip_doc_ext("photo.pcraft", stem, sizeof(stem));
    assert(strcmp(stem, "photo") == 0);
    sp_strip_doc_ext("scan.JPEG", stem, sizeof(stem));
    assert(strcmp(stem, "scan") == 0);
    sp_strip_doc_ext("untitled", stem, sizeof(stem));
    assert(strcmp(stem, "untitled") == 0);

    /* 3. Non-overlapping palette & doc layout across 800x600, 1024x768, 1200x720. */
    for (i = 0; i < 3; ++i) {
        int sw = kRes[i][0], sh = kRes[i][1];
        SpLayout l;
        sp_state_compute_layout(sw, sh, &l);
        assert(l.tools_default_vis == 1);
        assert(l.options_default_vis == 1);
        assert(l.layers_default_vis == 1);
        assert(l.history_default_vis == 1);

        assert(l.options_y >= 40);
        assert(l.options_y + l.options_h + 18 <= l.doc_y);
        assert(l.tools_x + l.tools_w <= l.doc_x);
        assert(l.doc_x + l.doc_w <= l.layers_x);
        assert(l.layers_y + l.layers_h + 18 <= l.history_y);
        assert(l.history_y + l.history_h <= sh - 26);
        assert(l.doc_y + l.doc_h <= sh - 26);
        assert(l.tools_h >= 248); /* Fits all 14 icons + FG/BG swatches */

        assert(!rects_overlap(l.tools_x, l.tools_y, l.tools_w, l.tools_h,
                              l.doc_x, l.doc_y, l.doc_w, l.doc_h));
        assert(!rects_overlap(l.layers_x, l.layers_y, l.layers_w, l.layers_h,
                              l.doc_x, l.doc_y, l.doc_w, l.doc_h));
        assert(!rects_overlap(l.layers_x, l.layers_y, l.layers_w, l.layers_h,
                              l.history_x, l.history_y, l.history_w, l.history_h));
        assert(!rects_overlap(l.tools_x, l.tools_y, l.tools_w, l.tools_h,
                              l.options_x, l.options_y, l.options_w, l.options_h));
    }

    /* 4. Photoshop top-to-bottom layer ordering + Move Up/Down enable guards
       (engine.rs doc.layers is bottom-to-top: 0 = Background, count-1 = topmost). */
    assert(sp_layers_display_to_index(0, 3u) == 2);
    assert(sp_layers_display_to_index(1, 3u) == 1);
    assert(sp_layers_display_to_index(2, 3u) == 0);
    assert(sp_layers_display_to_index(3, 3u) == -1);
    assert(sp_layers_hit_row(40, 62, 59, 22, 0, 3u, &row, &is_eye) == 1 && row == 2 && is_eye == 0);
    assert(sp_layers_hit_row(12, 106, 59, 22, 0, 3u, &row, &is_eye) == 1 && row == 0 && is_eye == 1);
    {
        SpAppState mst;
        sp_state_load_demo_doc(&mst, "arrange.pcraft", 256, 256);
        assert(mst.layer_count >= 3u);
        mst.selected_layer = 0u; /* bottom layer: can Move Up, NOT Move Down */
        assert(sp_menus_command_enabled(&mst, SP_CMD_LAYER_MOVE_UP, 1, NULL) == 1);
        assert(sp_menus_command_enabled(&mst, SP_CMD_LAYER_MOVE_DOWN, 1, NULL) == 0);
        mst.selected_layer = mst.layer_count - 1u; /* top layer: can Move Down, NOT Move Up */
        assert(sp_menus_command_enabled(&mst, SP_CMD_LAYER_MOVE_UP, 1, NULL) == 0);
        assert(sp_menus_command_enabled(&mst, SP_CMD_LAYER_MOVE_DOWN, 1, NULL) == 1);
        mst.selected_layer = 1u; /* middle layer: both enabled */
        assert(sp_menus_command_enabled(&mst, SP_CMD_LAYER_MOVE_UP, 1, NULL) == 1);
        assert(sp_menus_command_enabled(&mst, SP_CMD_LAYER_MOVE_DOWN, 1, NULL) == 1);
    }
    printf("  [PASS] test_m2_live_fixes\n");
}

static void test_m3_live_qa_fixes(void)
{
    static const int kAllRes[4][2] = {{800, 600}, {1024, 768}, {1152, 870}, {1200, 720}};
    uint32_t i;

    /* 1. Full 22px doc title bar sits cleanly below Tool Options on all non-compact sizes. */
    for (i = 0; i < 4u; ++i) {
        int sw = kAllRes[i][0], sh = kAllRes[i][1];
        SpLayout l;
        sp_state_compute_layout(sw, sh, &l);
        assert(l.doc_y - 22 >= l.options_y + l.options_h);
        assert(l.doc_y + l.doc_h <= sh - 28);
        assert(!rects_overlap(l.options_x, l.options_y, l.options_w, l.options_h,
                              l.doc_x, l.doc_y - 22, l.doc_w, l.doc_h + 22));
    }

    /* 2. P1 broker-rev lockstep regression (Repro #1: Average preview+cancel -> Gaussian Blur). */
    {
        uint32_t broker_rev = 0u; /* StreamCommit does not bump broker doc_revs. */
        uint32_t h = 1u;
        uint32_t sim_broker_doc_rev = 0u;

        /* Blend Mode, Layer Opacity, Move Down, Opacity Drag (4 edits) */
        for (i = 0; i < 4u; ++i) {
            assert(broker_rev == sim_broker_doc_rev);
            sim_broker_doc_rev++;
            sp_sync_broker_rev(&broker_rev, h, sim_broker_doc_rev);
        }
        assert(broker_rev == 4u && sim_broker_doc_rev == 4u);

        /* Average preview.set: broker bumps to 5 even though engine.rs JSON revision stays 4. */
        assert(broker_rev == sim_broker_doc_rev);
        sim_broker_doc_rev++;
        sp_sync_broker_rev(&broker_rev, h, sim_broker_doc_rev);
        assert(broker_rev == 5u);

        /* Cancel -> preview.clear: broker accepts rev 5 and bumps to 6. */
        assert(broker_rev == sim_broker_doc_rev);
        sim_broker_doc_rev++;
        sp_sync_broker_rev(&broker_rev, h, sim_broker_doc_rev);
        assert(broker_rev == 6u);

        /* Subsequent Gaussian Blur MUST match broker rev 6 (never stale engine_rev 4!). */
        assert(broker_rev == sim_broker_doc_rev);
    }

    /* 3. P1 broker-rev lockstep regression (Repro #2: New -> Brush Stroke -> OP_INSPECT -> edits). */
    {
        uint32_t broker_rev = 99u;
        uint32_t sim_broker_doc_rev = 0u; /* Newly created handle 2 starts at rev 0. */
        uint32_t new_h = 2u;

        /* document.new ran with req_handle == 0; new doc must start at broker_rev == 0. */
        sp_sync_broker_rev(&broker_rev, 0u, 7u);
        assert(broker_rev == 0u);

        /* Brush Stroke on handle 2 bumps broker doc_revs[2] to 1. */
        assert(broker_rev == sim_broker_doc_rev);
        sim_broker_doc_rev++;
        sp_sync_broker_rev(&broker_rev, new_h, sim_broker_doc_rev);
        assert(broker_rev == 1u);

        /* OP_INSPECT bumps broker doc_revs[2] to 2 while engine.rs JSON revision stays 1. */
        assert(broker_rev == sim_broker_doc_rev);
        sim_broker_doc_rev++;
        sp_sync_broker_rev(&broker_rev, new_h, sim_broker_doc_rev);
        assert(broker_rev == 2u);

        /* History jump, Undo, Rect Marquee, Levels histogram MUST all match broker rev 2..6. */
        for (i = 0; i < 4u; ++i) {
            assert(broker_rev == sim_broker_doc_rev);
            sim_broker_doc_rev++;
            sp_sync_broker_rev(&broker_rev, new_h, sim_broker_doc_rev);
        }
        assert(broker_rev == 6u);
    }

    /* 4. Offline demo doc bottom-to-top layer order matches engine.rs & Photoshop display. */
    {
        SpAppState ds;
        sp_state_load_demo_doc(&ds, "SheepPhotoSample.pcraft", 512, 512);
        assert(ds.layer_count == 3u);
        assert(strcmp(ds.layers[0].name, "BackgroundGradient") == 0);
        assert(strcmp(ds.layers[1].name, "ForegroundGroup") == 0);
        assert(strcmp(ds.layers[2].name, "TopPattern") == 0);
        assert(ds.selected_layer == 2u);
        /* Display row 0 (top) maps to TopPattern (index 2). */
        assert(sp_layers_display_to_index(0, ds.layer_count) == 2);
        assert(sp_layers_display_to_index(2, ds.layer_count) == 0);
    }

    /* 5. Sibling-aware reorder blocks moving only-child TopDetail past group boundary. */
    {
        SpAppState gs;
        uint32_t target = 99u;
        sp_state_init(&gs);
        gs.doc_loaded = 1;
        gs.layer_count = 3u;
        gs.layers[0].id = 1u; gs.layers[0].depth = 0u;
        gs.layers[1].id = 2u; gs.layers[1].depth = 0u; gs.layers[1].is_group = 1u;
        gs.layers[2].id = 3u; gs.layers[2].depth = 1u; /* only child inside group */
        gs.selected_layer = 2u;
        assert(sp_layer_sibling_reorder_target(&gs, 1, &target) == 0);
        assert(sp_layer_sibling_reorder_target(&gs, 0, &target) == 0);

        /* Two siblings inside group allow sibling-relative 0 <-> 1 moves. */
        gs.layer_count = 4u;
        gs.layers[3].id = 4u; gs.layers[3].depth = 1u;
        gs.selected_layer = 3u;
        assert(sp_layer_sibling_reorder_target(&gs, 0, &target) == 1 && target == 0u);
        assert(sp_layer_sibling_reorder_target(&gs, 1, &target) == 0);
        gs.selected_layer = 2u;
        assert(sp_layer_sibling_reorder_target(&gs, 1, &target) == 1 && target == 1u);
        assert(sp_layer_sibling_reorder_target(&gs, 0, &target) == 0);
    }

    /* 6. All 5 Export commands (PNG, JPEG, TIFF, WebP, PSD/PSB) build valid dialogs & JSON. */
    {
        static const uint32_t kExpKinds[5] = {
            SP_STREAM_KIND_EXPORT_PNG,
            SP_STREAM_KIND_EXPORT_JPEG,
            SP_STREAM_KIND_EXPORT_TIFF,
            SP_STREAM_KIND_EXPORT_WEBP,
            SP_STREAM_KIND_EXPORT_PSD
        };
        SpSchemaCatalog scratch;
        SpDialogModel dm;
        char meta[256];
        for (i = 0; i < 5u; ++i) {
            const SpSchemaCmd *cmd = sp_dialog_builtin_export_cmd(kExpKinds[i], &scratch);
            assert(cmd != NULL);
            if (cmd->param_count > 0u) {
                assert(sp_dialog_model_init(&dm, &scratch, cmd, 1152, 870) == 1);
                assert(sp_dialog_encode_params_json(&dm, meta, sizeof(meta)) > 0);
                if (kExpKinds[i] == SP_STREAM_KIND_EXPORT_PSD) {
                    assert(strstr(meta, "\"force_psb\":false") != NULL);
                }
            }
        }
    }
    printf("  [PASS] test_m3_live_qa_fixes\n");
}

static void test_m3_polish_fixes(void)
{
    /* 1. [T] badge parsing: engine.rs emits LayerContent::kind_name() == "Type",
          while unit fixtures may emit "text". Accept both (and "Group"/"group"). */
    {
        static const char kTextInspect[] =
            "{\"handle\":1,\"revision\":3,\"width\":800,\"height\":600,"
            "\"layer_count\":2,\"active_layer_id\":11,\"has_selection\":true,"
            "\"history_index\":2,\"history_len\":3,"
            "\"history\":[{\"index\":0,\"label\":\"Open\",\"active\":false},"
            "{\"index\":1,\"label\":\"Add Text\",\"active\":false},"
            "{\"index\":2,\"label\":\"Gaussian Blur\",\"active\":true}],"
            "\"layers\":["
            "{\"id\":10,\"name\":\"Bg\",\"kind\":\"Group\",\"visible\":true,\"blend_mode\":\"Normal\",\"opacity\":1.0},"
            "{\"id\":11,\"name\":\"Hello OS 9!\",\"kind\":\"Type\",\"visible\":true,\"blend_mode\":\"Normal\",\"opacity\":1.0},"
            "{\"id\":12,\"name\":\"Legacy\",\"kind\":\"text\",\"visible\":true,\"blend_mode\":\"Normal\",\"opacity\":1.0}"
            "]}";
        SpInspectInfo info;
        SpAppState st;
        assert(sp_wire_parse_inspect(kTextInspect, strlen(kTextInspect), &info) == 1);
        assert(info.parsed_layers == 3u);
        assert(info.layers[0].is_group == 1u && info.layers[0].is_text == 0u);
        assert(info.layers[1].is_text == 1u && strcmp(info.layers[1].name, "Hello OS 9!") == 0);
        assert(info.layers[2].is_text == 1u);
        assert(info.has_selection == 1);
        assert(info.history_len == 3u && info.history_index == 2u);
        sp_state_init(&st);
        sp_state_apply_inspect(&st, &info, "text.pcraft");
        assert(st.has_selection == 1);
        assert(st.layers[1].is_text == 1u);
        assert(st.history_len == 3u && strcmp(st.history[2].label, "Gaussian Blur") == 0);
    }

    /* 2. OP_INSPECT chaining classifier for committed vs preview/read-only OP_EXEC JSON. */
    {
        static const char kBlur[] = "{\"cmd\":\"filter.blur.gaussianBlur\",\"params\":{\"radius\":3.0}}";
        static const char kLevels[] = "{\"cmd\":\"image.adjustments.levels\",\"params\":{\"inBlack\":10}}";
        static const char kCurves[] = "{\"cmd\":\"image.adjustments.curves\",\"params\":{\"points\":[[0,0],[255,255]]}}";
        static const char kHistJump[] = "{\"cmd\":\"history.jump\",\"params\":{\"index\":1}}";
        static const char kCrop[] = "{\"cmd\":\"document.crop\",\"params\":{\"x\":0,\"y\":0,\"w\":320,\"h\":240}}";
        static const char kPrevSet[] = "{\"cmd\":\"preview.set\",\"params\":{\"cmd\":\"filter.blur.gaussianBlur\",\"params\":{\"radius\":3.0}}}";
        static const char kPrevClear[] = "{\"cmd\":\"preview.clear\",\"params\":{}}";
        static const char kHistogram[] = "{\"cmd\":\"document.histogram\",\"params\":{}}";
        static const char kScale[] = "{\"cmd\":\"view.setScale\",\"params\":{\"num\":1,\"den\":2}}";
        static const char kSample[] = "{\"cmd\":\"color.sample\",\"params\":{\"x\":10,\"y\":10}}";
        assert(sp_exec_json_needs_inspect(kBlur, strlen(kBlur)) == 1);
        assert(sp_exec_json_needs_inspect(kLevels, strlen(kLevels)) == 1);
        assert(sp_exec_json_needs_inspect(kCurves, strlen(kCurves)) == 1);
        assert(sp_exec_json_needs_inspect(kHistJump, strlen(kHistJump)) == 1);
        assert(sp_exec_json_needs_inspect(kCrop, strlen(kCrop)) == 1);
        assert(sp_exec_json_needs_inspect(kPrevSet, strlen(kPrevSet)) == 0);
        assert(sp_exec_json_needs_inspect(kPrevClear, strlen(kPrevClear)) == 0);
        assert(sp_exec_json_needs_inspect(kHistogram, strlen(kHistogram)) == 0);
        assert(sp_exec_json_needs_inspect(kScale, strlen(kScale)) == 0);
        assert(sp_exec_json_needs_inspect(kSample, strlen(kSample)) == 0);
    }

    /* 3. Brush stroke guard prevents local rev drift when engine is busy or group selected. */
    {
        SpAppState st;
        uint32_t rev_before;
        sp_state_load_demo_doc(&st, "ref-large.pcraft", 2048, 2048);
        st.active_tool = SP_TOOL_BRUSH;
        st.selected_layer = 2u; /* raster TopPattern */
        rev_before = st.doc_rev;
        assert(sp_state_can_submit_stroke(&st, 1, 0) == 0); /* engine busy -> block */
        assert(st.doc_rev == rev_before);
        assert(sp_state_can_submit_stroke(&st, 1, 1) == 1); /* engine ready + raster -> allow */
        st.selected_layer = 1u; /* ForegroundGroup */
        assert(sp_state_can_submit_stroke(&st, 1, 1) == 0); /* group -> block */
        st.layers[2].is_text = 1u; /* Type layer */
        st.selected_layer = 2u;
        assert(sp_state_can_submit_stroke(&st, 1, 1) == 0); /* text on engine -> block */
        assert(sp_state_can_submit_stroke(&st, 0, 0) == 1); /* offline demo doc -> allow */
    }

    /* 4. Crop / shrink blit clamping: stale GWorld pixels beyond new doc bounds never blit,
          and huge origins/zoom clamp safely to signed 16-bit QuickDraw coords. */
    {
        SpDocWindow dw;
        int32_t sw = 0, sh = 0;
        int vx0 = 0, vy0 = 0, vx1 = 0, vy1 = 0;
        memset(&dw, 0, sizeof(dw));
        dw.zoom_pct = 100;
        dw.gw_scale_den = 1;
        dw.canvas_w = 600;
        dw.canvas_h = 400;
        dw.gw_origin_x = 0;
        dw.gw_origin_y = 0;
        assert(sp_docwin_blit_bounds(&dw, 600, 400, 200u, 150u, &sw, &sh,
                                     &vx0, &vy0, &vx1, &vy1) == 1);
        assert(sw == 200 && sh == 150);
        assert(vx0 == 0 && vy0 == 0 && vx1 == 200 && vy1 == 150);

        /* Zoomed 200% with scaled engine divisor 2. */
        dw.zoom_pct = 200;
        dw.gw_scale_den = 1;
        assert(sp_docwin_blit_bounds(&dw, 600, 400, 200u, 150u, &sw, &sh,
                                     &vx0, &vy0, &vx1, &vy1) == 1);
        assert(sw == 200 && sh == 150);
        assert(vx0 == 0 && vy0 == 0 && vx1 == 400 && vy1 == 300);

        /* Zoomed out 50% with divisor 2 clamps odd dim cleanly. */
        dw.zoom_pct = 50;
        dw.gw_scale_den = 2;
        assert(sp_docwin_blit_bounds(&dw, 600, 400, 201u, 151u, &sw, &sh,
                                     &vx0, &vy0, &vx1, &vy1) == 1);
        assert(sw == 101 && sh == 76);
        assert(vx0 == 0 && vy0 == 0 && vx1 == 100 && vy1 == 75);

        /* Completely off-screen past int16 max returns 0 cleanly (no wraparound). */
        dw.zoom_pct = 800;
        dw.gw_scale_den = 16;
        dw.canvas_w = 1024;
        dw.canvas_h = 768;
        dw.gw_origin_x = 0;
        dw.gw_origin_y = 0;
        dw.scroll_x = -20000;
        dw.scroll_y = -20000;
        assert(sp_docwin_blit_bounds(&dw, 1024, 768, 8192u, 8192u, &sw, &sh,
                                     &vx0, &vy0, &vx1, &vy1) == 0);

        /* Straddling int16 max clamps cleanly to [32000, 32767] without overflow. */
        dw.scroll_x = -4000;
        dw.scroll_y = -4000;
        assert(sp_docwin_blit_bounds(&dw, 1024, 768, 8192u, 8192u, &sw, &sh,
                                     &vx0, &vy0, &vx1, &vy1) == 1);
        assert(vx0 == 32000 && vy0 == 32000 && vx1 == 32767 && vy1 == 32767);
    }

    /* 5. Stale marching ants cleared on OP_INSPECT when has_selection == 0. */
    {
        SpDocWindow dw;
        memset(&dw, 0, sizeof(dw));
        dw.sel_outline.has_selection = 1;
        dw.sel_outline.seg_count = 4u;
        dw.sel_phase = 5;
        /* Keep ants when inspect still reports active selection. */
        assert(sp_docwin_sync_selection_from_inspect(&dw, 1) == 0);
        assert(dw.sel_outline.has_selection == 1 && dw.sel_outline.seg_count == 4u);
        /* Clear ants and report dirty=1 when inspect reports no selection. */
        assert(sp_docwin_sync_selection_from_inspect(&dw, 0) == 1);
        assert(dw.sel_outline.has_selection == 0 && dw.sel_outline.seg_count == 0u && dw.sel_phase == 0);
        /* Repeated clear is a no-op (returns 0). */
        assert(sp_docwin_sync_selection_from_inspect(&dw, 0) == 0);
    }

    /* 6. Multi-doc promotion keeps per-slot state isolated after closing front doc. */
    {
        SpAppState slots[SP_DOCWIN_MAX_DOCS];
        SpInspectInfo info1, info2;
        static const char kDoc1[] =
            "{\"handle\":1,\"revision\":0,\"width\":1024,\"height\":768,"
            "\"layer_count\":1,\"active_layer_id\":1,\"has_selection\":false,"
            "\"history_index\":0,\"history_len\":1,"
            "\"history\":[{\"index\":0,\"label\":\"New\",\"active\":true}],"
            "\"layers\":[{\"id\":1,\"name\":\"Background\",\"kind\":\"raster\",\"visible\":true,\"blend_mode\":\"Normal\",\"opacity\":1.0}]}";
        static const char kDoc2[] =
            "{\"handle\":2,\"revision\":3,\"width\":800,\"height\":600,"
            "\"layer_count\":1,\"active_layer_id\":1,\"has_selection\":false,"
            "\"history_index\":3,\"history_len\":4,"
            "\"history\":[{\"index\":0,\"label\":\"New\",\"active\":false},"
            "{\"index\":1,\"label\":\"Brush\",\"active\":false},"
            "{\"index\":2,\"label\":\"Blur\",\"active\":false},"
            "{\"index\":3,\"label\":\"Crop\",\"active\":true}],"
            "\"layers\":[{\"id\":1,\"name\":\"Background\",\"kind\":\"raster\",\"visible\":true,\"blend_mode\":\"Normal\",\"opacity\":1.0}]}";
        assert(sp_wire_parse_inspect(kDoc1, strlen(kDoc1), &info1) == 1);
        assert(sp_wire_parse_inspect(kDoc2, strlen(kDoc2), &info2) == 1);
        sp_state_init(&slots[0]);
        sp_state_init(&slots[1]);
        sp_state_apply_inspect(&slots[0], &info1, "Untitled.pcraft");
        sp_state_apply_inspect(&slots[1], &info2, "Untitled.pcraft");
        assert(slots[0].history_len == 1u && slots[1].history_len == 4u);
        /* Closing slot 1 resets its state cleanly; promoted slot 0 keeps its own History (1). */
        sp_state_init(&slots[1]);
        assert(slots[1].doc_loaded == 0 && slots[1].history_len == 0u);
        assert(slots[0].doc_loaded == 1 && slots[0].history_len == 1u);
        assert(strcmp(slots[0].history[0].label, "New") == 0);
    }
    printf("  [PASS] test_m3_polish_fixes\n");
}

static void test_live_paint_queue_and_preview_gate(void)
{
    SpLivePaintQueue q;
    float out[48][3];
    size_t n = 0u;
    int i;

    /* 1. Init and duplicate suppression. */
    sp_live_q_init(&q, 10.0f, 20.0f);
    assert(q.count == 1u);
    sp_live_q_push(&q, 10.0f, 20.0f);
    assert(q.count == 1u);
    sp_live_q_push(&q, 12.0f, 22.0f);
    assert(q.count == 2u);
    sp_live_q_push(&q, 12.0f, 22.0f);
    assert(q.count == 2u);

    /* 2. Take chunk carries last flushed point forward as anchor. */
    assert(sp_live_q_take_chunk(&q, out, 48u, &n) == 2u && n == 2u);
    assert(out[0][0] == 10.0f && out[0][1] == 20.0f);
    assert(out[1][0] == 12.0f && out[1][1] == 22.0f);
    assert(q.count == 1u && q.pts[0][0] == 12.0f && q.pts[0][1] == 22.0f);
    assert(sp_live_q_take_chunk(&q, out, 48u, &n) == 0u && n == 0u);

    /* 3. Decimation at capacity preserves first anchor and always keeps latest endpoint. */
    sp_live_q_init(&q, 0.0f, 0.0f);
    for (i = 1; i <= 150; ++i) {
        sp_live_q_push(&q, (float)i, (float)(i * 2));
    }
    assert(q.count >= 2u && q.count <= SP_LIVE_Q_CAP);
    assert(q.pts[0][0] == 0.0f && q.pts[0][1] == 0.0f);
    assert(q.pts[q.count - 1u][0] == 150.0f && q.pts[q.count - 1u][1] == 300.0f);

    /* 4. Taking a capped chunk preserves remaining points with seamless overlap. */
    sp_live_q_init(&q, 0.0f, 0.0f);
    for (i = 1; i <= 55; ++i) {
        sp_live_q_push(&q, (float)i, 0.0f);
    }
    assert(q.count == 56u);
    assert(sp_live_q_take_chunk(&q, out, 48u, &n) == 48u && n == 48u);
    assert(out[0][0] == 0.0f && out[47][0] == 47.0f);
    assert(q.count == 9u && q.pts[0][0] == 47.0f && q.pts[8][0] == 55.0f);

    /* 5. QuickDraw local preview gating: opaque solid brush only. */
    assert(sp_live_paint_allow_qd_preview(0, 100, 100) == 1);
    assert(sp_live_paint_allow_qd_preview(0, 85, 85) == 1);
    assert(sp_live_paint_allow_qd_preview(0, 84, 100) == 0);
    assert(sp_live_paint_allow_qd_preview(0, 100, 84) == 0);
    assert(sp_live_paint_allow_qd_preview(1, 100, 100) == 0);

    /* 6. Zoomed round-dab preview diameter scaling and bounds clamping. */
    assert(sp_docwin_preview_view_diameter(12, 100) == 12);
    assert(sp_docwin_preview_view_diameter(12, 0) == 12);
    assert(sp_docwin_preview_view_diameter(12, 200) == 24);
    assert(sp_docwin_preview_view_diameter(12, 50) == 6);
    assert(sp_docwin_preview_view_diameter(1, 25) == 1);
    assert(sp_docwin_preview_view_diameter(200, 800) == 512);
    printf("  [PASS] test_live_paint_queue_and_preview_gate\n");
}

int main(void)
{
    printf("Running SheepPhoto M3 Rich UI tests...\n");
    test_levels_hist_auto_and_json();
    test_curves_spline_points_and_json();
    test_selection_lasso_and_crop();
    test_text_dlg_validation_and_json();
    test_multidoc_gworld_budget_and_window_menu();
    test_m2_live_fixes();
    test_m3_live_qa_fixes();
    test_m3_polish_fixes();
    test_live_paint_queue_and_preview_gate();
    printf("ALL SheepPhoto M3 Rich UI tests PASSED!\n");
    return 0;
}
