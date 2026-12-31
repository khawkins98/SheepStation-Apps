#include "sp_dialog.h"
#include "sp_docwin.h"
#include "sp_layers_ui.h"
#include "sp_menus.h"
#include "sp_state.h"
#include "sp_tools_ui.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char *read_file_all(const char *path, size_t *out_len)
{
    FILE *f = fopen(path, "rb");
    long sz;
    char *buf;
    if (!f) return NULL;
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return NULL; }
    sz = ftell(f);
    if (sz <= 0 || sz > 4 * 1024 * 1024) { fclose(f); return NULL; }
    rewind(f);
    buf = (char *)malloc((size_t)sz + 1u);
    if (!buf) { fclose(f); return NULL; }
    if (fread(buf, 1u, (size_t)sz, f) != (size_t)sz) {
        free(buf);
        fclose(f);
        return NULL;
    }
    buf[sz] = '\0';
    fclose(f);
    if (out_len) *out_len = (size_t)sz;
    return buf;
}

static void test_schema_paging_and_dialog_encoding(void)
{
    static SpSchemaCatalog cat;
    char req[128];
    const char *page1 =
        "{\"total\":2,\"offset\":0,\"limit\":1,\"next_offset\":1,\"commands\":[{"
        "\"id\":\"filter.blur.gaussianBlur\",\"label\":\"Gaussian Blur\",\"category\":\"filter\","
        "\"menu\":[\"Filter\",\"Blur\"],\"params\":["
        "{\"key\":\"radius\",\"type\":\"range\",\"min\":0.1,\"max\":100.0,\"default\":4.5,\"unit\":\"px\"},"
        "{\"key\":\"preserve\",\"type\":\"bool\",\"default\":true},"
        "{\"key\":\"mode\",\"type\":\"choice\",\"choices\":[\"fast\",\"exact\"],\"default\":\"exact\"},"
        "{\"key\":\"tint\",\"type\":\"color\"}"
        "]}]}";
    const char *page2 =
        "{\"total\":2,\"offset\":1,\"limit\":1,\"next_offset\":null,\"commands\":[{"
        "\"id\":\"filter.test.many\",\"label\":\"Many Params\",\"category\":\"filter\","
        "\"menu\":[\"Filter\",\"Other\"],\"params\":["
        "{\"key\":\"p1\",\"type\":\"int\",\"min\":0,\"max\":10,\"default\":1},"
        "{\"key\":\"p2\",\"type\":\"int\",\"min\":0,\"max\":10,\"default\":2},"
        "{\"key\":\"p3\",\"type\":\"int\",\"min\":0,\"max\":10,\"default\":3},"
        "{\"key\":\"p4\",\"type\":\"int\",\"min\":0,\"max\":10,\"default\":4},"
        "{\"key\":\"p5\",\"type\":\"int\",\"min\":0,\"max\":10,\"default\":5},"
        "{\"key\":\"p6\",\"type\":\"int\",\"min\":0,\"max\":10,\"default\":6},"
        "{\"key\":\"p7\",\"type\":\"int\",\"min\":0,\"max\":10,\"default\":7},"
        "{\"key\":\"p8\",\"type\":\"int\",\"min\":0,\"max\":10,\"default\":8},"
        "{\"key\":\"p9\",\"type\":\"int\",\"min\":0,\"max\":10,\"default\":9},"
        "{\"key\":\"p10\",\"type\":\"int\",\"min\":0,\"max\":10,\"default\":10},"
        "{\"key\":\"p11\",\"type\":\"int\",\"min\":0,\"max\":10,\"default\":1},"
        "{\"key\":\"p12\",\"type\":\"int\",\"min\":0,\"max\":10,\"default\":2},"
        "{\"key\":\"p13\",\"type\":\"int\",\"min\":0,\"max\":10,\"default\":3}"
        "]}]}";
    uint32_t next_off = 0;
    int has_more = 0;
    SpDialogModel dm;
    char out[1024];
    int idx;

    assert(sp_schema_fmt_page_req(req, sizeof(req), 16, 16) > 0);
    assert(strcmp(req, "{\"section\":\"commands\",\"offset\":16,\"limit\":16}") == 0);

    sp_schema_init(&cat);
    assert(sp_schema_parse_page(&cat, page1, strlen(page1), &next_off, &has_more) == 1);
    assert(has_more == 1 && next_off == 1 && cat.cmd_count == 1 && !cat.complete);

    assert(sp_schema_parse_page(&cat, page2, strlen(page2), &next_off, &has_more) == 1);
    assert(has_more == 0 && cat.cmd_count == 2 && cat.complete == 1);

    idx = sp_schema_find_cmd(&cat, "filter.blur.gaussianBlur");
    assert(idx == 0);
    assert(sp_dialog_model_init(&dm, &cat, &cat.cmds[idx], 640, 480) == 1);
    assert(dm.height <= SP_DIALOG_MAX_HEIGHT);
    assert(dm.supports_preview == 1 && dm.preview_enabled == 1);
    assert(dm.page_count == 1);

    assert(sp_dialog_encode_exec_json(&dm, out, sizeof(out), "blur") > 0);
    assert(strstr(out, "\"cmd\":\"filter.blur.gaussianBlur\"") != NULL);
    assert(strstr(out, "\"radius\":4.500") != NULL);
    assert(strstr(out, "\"preserve\":true") != NULL);
    assert(strstr(out, "\"mode\":\"exact\"") != NULL);
    assert(strstr(out, "\"coalesce\":\"blur\"") != NULL);

    assert(sp_dialog_encode_preview_json(&dm, out, sizeof(out)) > 0);
    assert(strstr(out, "\"cmd\":\"preview.set\"") != NULL);
    assert(strstr(out, "\"cmd\":\"filter.blur.gaussianBlur\"") != NULL);

    /* 13 params must paginate cleanly to stay <= 380 px on 640x480! */
    idx = sp_schema_find_cmd(&cat, "filter.test.many");
    assert(idx == 1);
    assert(sp_dialog_model_init(&dm, &cat, &cat.cmds[idx], 640, 480) == 1);
    assert(dm.height <= SP_DIALOG_MAX_HEIGHT);
    assert(dm.page_count >= 2);
    sp_dialog_model_set_page(&dm, 1);
    assert(dm.page == 1 && dm.height <= SP_DIALOG_MAX_HEIGHT);
    assert(dm.rows[dm.param_count - 1].w > 0);

    /* Built-in export option dialog. */
    {
        static SpSchemaCatalog scratch;
        const SpSchemaCmd *ec = sp_dialog_builtin_export_cmd(SP_STREAM_KIND_EXPORT_WEBP, &scratch);
        assert(ec != NULL && ec->param_count == 2);
        assert(sp_dialog_model_init(&dm, &scratch, ec, 640, 480) == 1);
        assert(sp_dialog_encode_params_json(&dm, out, sizeof(out)) > 0);
        assert(strcmp(out, "{\"quality\":85,\"lossless\":false}") == 0);
    }
}

static void test_menus_real_m1_schema_limits(void)
{
    static SpSchemaCatalog cat;
    static SpMenuModel model;
    SpAppState st;
    uint32_t i;
    int top_count = 0;
    const char *schema_path = getenv("SP_M1_SCHEMA_JSON");
    char *raw = NULL;
    size_t raw_len = 0;

    sp_state_load_demo_doc(&st, "menu.pcraft", 1024, 768);
    sp_schema_init(&cat);

    if (schema_path && schema_path[0]) {
        raw = read_file_all(schema_path, &raw_len);
    }
    if (raw) {
        /* Wrap full schema.json's "commands" array as a single page parser check
           (increase test-only framing by chunking directly via page parser loop). */
        const char *cmds_key = strstr(raw, "\"commands\":[");
        assert(cmds_key != NULL);
        /* Build valid SP_SCHEMA_MAX_REPLY_BYTES pages directly in memory. */
        {
            const char *p = cmds_key + strlen("\"commands\":[");
            uint32_t total_parsed = 0;
            while (*p && *p != ']') {
                static char page_buf[SP_SCHEMA_MAX_REPLY_BYTES];
                size_t pos = (size_t)snprintf(page_buf, sizeof(page_buf),
                                              "{\"total\":174,\"next_offset\":1,\"commands\":[");
                int in_page = 0;
                while (*p == ' ' || *p == ',' || *p == '\n' || *p == '\r' || *p == '\t') p++;
                while (*p == '{' && in_page < 16) {
                    const char *start = p;
                    int depth = 0, in_str = 0;
                    while (*p) {
                        char ch = *p++;
                        if (in_str) {
                            if (ch == '\\' && *p) p++;
                            else if (ch == '"') in_str = 0;
                        } else {
                            if (ch == '"') in_str = 1;
                            else if (ch == '{') depth++;
                            else if (ch == '}') { depth--; if (depth == 0) break; }
                        }
                    }
                    {
                        size_t clen = (size_t)(p - start);
                        assert(pos + clen + 8u < sizeof(page_buf));
                        if (in_page > 0) page_buf[pos++] = ',';
                        memcpy(page_buf + pos, start, clen);
                        pos += clen;
                        in_page++;
                    }
                    while (*p == ' ' || *p == ',' || *p == '\n' || *p == '\r' || *p == '\t') p++;
                }
                pos += (size_t)snprintf(page_buf + pos, sizeof(page_buf) - pos, "]}");
                {
                    uint32_t no = 0;
                    int hm = 0;
                    assert(sp_schema_parse_page(&cat, page_buf, pos, &no, &hm) == 1);
                    total_parsed += (uint32_t)in_page;
                }
            }
            assert(total_parsed >= 174u && total_parsed <= SP_SCHEMA_MAX_CMDS);
            assert(cat.cmd_count == total_parsed);
            printf("  loaded real schema.json: %u cmds, %u params, %u choices\n",
                   (unsigned)cat.cmd_count, (unsigned)cat.param_count, (unsigned)cat.choice_count);
        }
        free(raw);
    }

    assert(sp_menus_build_model(&model, &cat, &st) == 1);
    assert(sp_menus_validate_limits(&model) == 1);

    for (i = 0; i < model.menu_count; ++i) {
        assert(model.menus[i].item_count <= SP_MENU_MAX_ITEMS);
        if (!model.menus[i].is_submenu) top_count++;
    }
    /* Exactly 11 top-level menus: Apple + 10 upstream PhotoCraft app menus. */
    assert(top_count == 11);
    assert(SP_BLEND_MODE_COUNT == 34u);

    /* Verify exact top-level menu order & IDs. */
    {
        static const int kExpectedTop[11] = {
            SP_MID_APPLE, SP_MID_FILE, SP_MID_EDIT, SP_MID_IMAGE,
            SP_MID_LAYER, SP_MID_TYPE, SP_MID_SELECT, SP_MID_FILTER,
            SP_MID_VIEW, SP_MID_WINDOW, SP_MID_HELP
        };
        int ti = 0;
        uint32_t max_items = 0u;
        for (i = 0; i < model.menu_count; ++i) {
            if (model.menus[i].item_count > max_items) {
                max_items = model.menus[i].item_count;
            }
            if (!model.menus[i].is_submenu) {
                assert(ti < 11 && model.menus[i].menu_id == kExpectedTop[ti]);
                ti++;
            }
        }
        assert(ti == 11);
        assert(max_items <= SP_MENU_MAX_ITEMS);
        printf("  menus verified: %d top-level, %u total menus/submenus, max_items=%u/%u\n",
               top_count, (unsigned)model.menu_count, (unsigned)max_items,
               (unsigned)SP_MENU_MAX_ITEMS);
    }

    /* Ensure Blend Mode submenu (28 + More = 29 <= 31) and More Blend Modes (6 <= 31). */
    {
        const SpMenuDef *bm = sp_menus_find(&model, SP_MID_SUB_BLEND);
        const SpMenuDef *bmm = sp_menus_find(&model, SP_MID_SUB_BLEND_MORE);
        assert(bm && bm->item_count == 29u);
        assert(bmm && bmm->item_count == 6u);
    }

    /* Verify Type, Help, Edit, Layer, View, Window, and More Tools submenus. */
    {
        const SpMenuDef *tm = sp_menus_find(&model, SP_MID_TYPE);
        const SpMenuDef *hm = sp_menus_find(&model, SP_MID_HELP);
        const SpMenuDef *em = sp_menus_find(&model, SP_MID_EDIT);
        const SpMenuDef *lm = sp_menus_find(&model, SP_MID_LAYER);
        const SpMenuDef *vm = sp_menus_find(&model, SP_MID_VIEW);
        const SpMenuDef *mt = sp_menus_find(&model, SP_MID_SUB_TOOLS_MORE);
        int found_ft = 0, found_rast = 0, found_styles = 0, found_adj = 0;
        int found_guides = 0, found_grid = 0, found_snap = 0, found_tb = 0;
        int found_help_about = 0, found_keys = 0, found_caps = 0;
        int found_type_new = 0, found_type_rast = 0, found_type_sz = 0;
        int found_type_wt = 0, found_type_al = 0;

        assert(tm && tm->item_count <= SP_MENU_MAX_ITEMS);
        for (i = 0; i < tm->item_count; ++i) {
            if (tm->items[i].cmd_id == SP_CMD_TYPE_NEW_LAYER) found_type_new = 1;
            if (tm->items[i].cmd_id == SP_CMD_TYPE_RASTERIZE) found_type_rast = 1;
            if (tm->items[i].submenu_id == SP_MID_SUB_TYPE_SIZE) found_type_sz = 1;
            if (tm->items[i].submenu_id == SP_MID_SUB_TYPE_WEIGHT) found_type_wt = 1;
            if (tm->items[i].submenu_id == SP_MID_SUB_TYPE_ALIGN) found_type_al = 1;
        }
        assert(found_type_new && found_type_rast && found_type_sz && found_type_wt && found_type_al);

        assert(hm && hm->item_count <= SP_MENU_MAX_ITEMS);
        for (i = 0; i < hm->item_count; ++i) {
            if (hm->items[i].cmd_id == SP_CMD_ABOUT) found_help_about = 1;
            if (hm->items[i].cmd_id == SP_CMD_HELP_SHORTCUTS) found_keys = 1;
            if (hm->items[i].cmd_id == SP_CMD_HELP_CAPABILITIES) found_caps = 1;
        }
        assert(found_help_about && found_keys && found_caps);

        assert(em && em->item_count <= SP_MENU_MAX_ITEMS);
        for (i = 0; i < em->item_count; ++i) {
            if (em->items[i].cmd_id == SP_CMD_EDIT_FREE_TRANSFORM && em->items[i].key == 'T') found_ft = 1;
        }
        assert(found_ft);

        assert(lm && lm->item_count <= SP_MENU_MAX_ITEMS);
        for (i = 0; i < lm->item_count; ++i) {
            if (lm->items[i].submenu_id == SP_MID_SUB_LAYER_ADJ) found_adj = 1;
            if (lm->items[i].cmd_id == SP_CMD_LAYER_STYLES) found_styles = 1;
            if (lm->items[i].cmd_id == SP_CMD_LAYER_RASTERIZE) found_rast = 1;
        }
        assert(found_adj && found_styles && found_rast);

        assert(vm && vm->item_count <= SP_MENU_MAX_ITEMS);
        for (i = 0; i < vm->item_count; ++i) {
            if (vm->items[i].submenu_id == SP_MID_SUB_GUIDES) found_guides = 1;
            if (vm->items[i].cmd_id == SP_CMD_VIEW_GRID) found_grid = 1;
            if (vm->items[i].cmd_id == SP_CMD_VIEW_SNAP) found_snap = 1;
            if (vm->items[i].cmd_id == SP_CMD_VIEW_TASK_BAR) found_tb = 1;
        }
        assert(found_guides && found_grid && found_snap && found_tb);

        assert(mt && mt->item_count == 21u);
    }

    /* Check command gate works with closed palettes. */
    st.layers_palette_open = 0;
    st.tools_palette_open = 0;
    assert(sp_menus_command_enabled(&st, SP_CMD_TOOL_BRUSH, 1, &cat) == 1);
    assert(sp_menus_command_enabled(&st, SP_CMD_EXPORT_PNG, 1, &cat) == 1);
    assert(sp_menus_command_enabled(&st, SP_CMD_EXPORT_PNG, 0, &cat) == 0);
    assert(sp_menus_command_enabled(&st, SP_CMD_HELP_SHORTCUTS, 0, &cat) == 1);
    assert(sp_menus_command_enabled(&st, SP_CMD_HELP_CAPABILITIES, 0, &cat) == 1);
    assert(sp_menus_command_enabled(&st, SP_CMD_TYPE_NEW_LAYER, 1, &cat) == 1);
    assert(sp_menus_command_enabled(&st, SP_CMD_EDIT_FREE_TRANSFORM, 1, &cat) == 1);
}

static void test_docwin_speedups_and_transforms(void)
{
    SpDocWindow dw;
    SpAppState st;
    SpTileReq r1 = {0, 0, 256, 256};
    SpTileReq r2 = {256, 0, 256, 256};
    SpTileReq r3 = {512, 0, 256, 256};
    SpTileReq out_r;
    SpRect sr;
    uint32_t sub = 0, num = 0, den = 0, wait_t = 0;
    int vx, vy, dx, dy;
    static const int kZooms[10] = {25, 33, 50, 67, 100, 150, 200, 300, 400, 800};
    int i;
    uint8_t src_rgba[16] = {
        10, 20, 30, 255,
        200, 100, 50, 0,
        100, 150, 200, 128,
        255, 255, 255, 255
    };
    uint8_t dst_argb[16];

    memset(&dw, 0, sizeof(dw));
    sp_state_load_demo_doc(&st, "doc.pcraft", 2048, 1536);
    dw.canvas_w = 560;
    dw.canvas_h = 460;

    for (i = 0; i < 10; ++i) {
        dw.zoom_pct = kZooms[i];
        dw.scroll_x = 120;
        dw.scroll_y = 80;
        sp_docwin_update_scroll_bounds(&dw, st.doc_w, st.doc_h);
        sp_docwin_doc_to_view(&dw, 320, 240, &vx, &vy);
        sp_docwin_view_to_doc(&dw, vx, vy, &dx, &dy);
        assert(abs(dx - 320) <= 4);
        assert(abs(dy - 240) <= 4);
    }

    assert(sp_docwin_fit_zoom_pct(2048, 1536, 560, 460) == 25);
    assert(sp_docwin_fit_zoom_pct(512, 384, 560, 460) == 100);

    sp_docwin_view_scale(100, &num, &den); assert(num == 1 && den == 1);
    sp_docwin_view_scale(200, &num, &den); assert(num == 1 && den == 1);
    sp_docwin_view_scale(50, &num, &den);  assert(num == 1 && den == 2);
    sp_docwin_view_scale(33, &num, &den);  assert(num == 1 && den == 4);
    sp_docwin_view_scale(25, &num, &den);  assert(num == 1 && den == 4);
    sp_docwin_view_scale(5, &num, &den);   assert(num == 1 && den == 16);

    /* Scroll clamping. */
    dw.zoom_pct = 100;
    sp_docwin_update_scroll_bounds(&dw, 1000, 800);
    dw.scroll_x = -50; dw.scroll_y = 9999;
    sp_docwin_clamp_scroll(&dw);
    assert(dw.scroll_x == 0 && dw.scroll_y == 800 - 460);

    /* Speedup #1: 2-inflight tile pipelining ring. */
    sp_tile_ring_reset(&dw.inflight);
    assert(sp_tile_ring_has_room(&dw.inflight) == 1);
    assert(sp_tile_ring_push(&dw.inflight, 101, 1, 1000, &r1) == 1);
    assert(sp_tile_ring_has_room(&dw.inflight) == 1);
    assert(sp_tile_ring_push(&dw.inflight, 102, 1, 1002, &r2) == 1);
    assert(sp_tile_ring_has_room(&dw.inflight) == 0);
    assert(sp_tile_ring_push(&dw.inflight, 103, 1, 1003, &r3) == 0);
    assert(sp_tile_ring_oldest_wait(&dw.inflight, 1010, &wait_t) == 1 && wait_t == 10);
    assert(sp_tile_ring_pop_match(&dw.inflight, 102, 1, &out_r, &sub) == 1);
    assert(out_r.x == 256 && sub == 1002 && dw.inflight.count == 1);
    assert(sp_tile_ring_pop_oldest(&dw.inflight, &out_r, &sub) == 1);
    assert(out_r.x == 0 && sub == 1000 && dw.inflight.count == 0);

    /* Speedup #2: tile-rect-only invalidation rect. */
    dw.scroll_x = 100; dw.scroll_y = 0; dw.zoom_pct = 100; dw.scale_den = 1;
    sp_docwin_tile_screen_rect(&dw, &r2, &sr);
    assert(sr.x0 == 156 && sr.y0 == 0 && sr.x1 == 412 && sr.y1 == 256);

    /* Scrolled 2048x2048 viewport at (1000, 1000) for 100% and 200% zoom. */
    {
        SpTileReq dq;
        int32_t gx, gy, sx, sy, cw, ch;
        int count = 0;
        dw.canvas_w = 560; dw.canvas_h = 460;
        dw.zoom_pct = 100; dw.scale_den = 1;
        dw.scroll_x = 1000; dw.scroll_y = 1000;
        sp_docwin_update_scroll_bounds(&dw, 2048, 2048);
        sp_docwin_reset_tiles(&dw);
        sp_docwin_queue_visible_tiles(&dw, 2048, 2048, 0, 0, 2048, 2048);
        assert(dw.gw_origin_x == 1000 && dw.gw_origin_y == 1000);
        while (sp_docwin_dequeue_tile(&dw, &dq)) {
            assert(dq.x + (int32_t)dq.w > 1000 && dq.x < 1560);
            assert(dq.y + (int32_t)dq.h > 1000 && dq.y < 1460);
            assert(sp_docwin_tile_gworld_rect(&dw, &dq, dw.canvas_w, dw.canvas_h,
                                              &gx, &gy, &sx, &sy, &cw, &ch) == 1);
            assert(gx >= 0 && gx + cw <= dw.canvas_w);
            assert(gy >= 0 && gy + ch <= dw.canvas_h);
            count++;
        }
        assert(count == 12); /* 4x3 tiles cover [1000,1560) x [1000,1460) */

        /* 200% zoom scrolled to (1000, 1000) -> visible doc [1000,1280) x [1000,1230) */
        dw.zoom_pct = 200; dw.scale_den = 1;
        dw.scroll_x = 1000; dw.scroll_y = 1000;
        sp_docwin_update_scroll_bounds(&dw, 2048, 2048);
        sp_docwin_reset_tiles(&dw);
        sp_docwin_queue_visible_tiles(&dw, 2048, 2048, 0, 0, 2048, 2048);
        count = 0;
        while (sp_docwin_dequeue_tile(&dw, &dq)) {
            assert(dq.x + (int32_t)dq.w > 1000 && dq.x < 1280);
            assert(dq.y + (int32_t)dq.h > 1000 && dq.y < 1230);
            count++;
        }
        assert(count == 4); /* 2x2 tiles cover [1000,1280) x [1000,1230) */

        /* Edge-aligned 1024x768 viewport queue never overflows SP_TILE_QUEUE_MAX (64). */
        dw.canvas_w = 1024; dw.canvas_h = 768;
        dw.zoom_pct = 100; dw.scale_den = 1;
        dw.scroll_x = 10; dw.scroll_y = 10;
        sp_docwin_update_scroll_bounds(&dw, 2048, 2048);
        sp_docwin_reset_tiles(&dw);
        sp_docwin_queue_visible_tiles(&dw, 2048, 2048, 0, 0, 2048, 2048);
        count = 0;
        while (sp_docwin_dequeue_tile(&dw, &dq)) count++;
        assert(count == 20); /* 5x4 edge-aligned tiles for 1024x768 */
    }

    /* Speedup #3: fast 32-bit opaque swizzle + transparent checkerboard parity. */
    sp_rgba8_to_qd_argb(src_rgba, dst_argb, 4, 1, 16, 0, 0);
    assert(dst_argb[0] == 0xFF && dst_argb[1] == 10 && dst_argb[2] == 20 && dst_argb[3] == 30);
    assert(dst_argb[4] == 0xFF && dst_argb[5] == 0xF2 && dst_argb[6] == 0xF2 && dst_argb[7] == 0xF2);
    assert(dst_argb[8] == 0xFF);
    assert(dst_argb[12] == 0xFF && dst_argb[13] == 255 && dst_argb[14] == 255 && dst_argb[15] == 255);

    /* Telemetry. */
    sp_telem_begin_batch(&dw.telem, 500);
    sp_telem_note_tile(&dw.telem, 503, 0);
    sp_telem_note_tile(&dw.telem, 507, 1);
    assert(dw.telem.first_tile_ticks == 503 && dw.telem.last_latency_ticks == 7);
    {
        char sbuf[96];
        sp_docwin_format_status(&dw, &st, "Ready", sbuf, sizeof(sbuf));
        assert(strstr(sbuf, "2048x1536") != NULL);
        assert(strstr(sbuf, "7t") != NULL);
    }

    /* Multi-resolution workspace layouts (640x480, 800x600, 1024x768, 1200x720). */
    {
        const int dims[4][2] = {{640, 480}, {800, 600}, {1024, 768}, {1200, 720}};
        for (i = 0; i < 4; ++i) {
            SpLayout l;
            sp_state_compute_layout(dims[i][0], dims[i][1], &l);
            assert(l.doc_x >= 0 && l.doc_x + l.doc_w <= dims[i][0]);
            assert(l.doc_y >= 20 && l.doc_y + l.doc_h <= dims[i][1] - 26);
            assert(l.layers_x >= 0 && l.layers_x + l.layers_w <= dims[i][0]);
            assert(l.tools_x >= 0 && l.tools_x + l.tools_w <= dims[i][0]);
        }
    }
}

static void test_hit_testing_and_selection_outline(void)
{
    SpTool t;
    int row = 0, is_eye = 0, cmd = 0, hidx = 0;
    SpSelOutline sel;
    const char *sel_json =
        "{\"has_selection\":true,\"bounds\":[10,20,110,120],\"truncated\":false,"
        "\"segments\":[[10,20,110,20],[110,20,110,120]]}";

    assert(sp_tools_hit_tool(10, 10, &t) == 1 && t == SP_TOOL_MOVE);
    assert(sp_tools_hit_tool(40, 10, &t) == 1 && t == SP_TOOL_MARQUEE_RECT);
    assert(sp_tools_hit_tool(10, 92, &t) == 1 && t == SP_TOOL_BRUSH);
    assert(sp_tools_hit_fg_swatch(16, 210) == 1);
    assert(sp_tools_hit_swap(46, 204) == 1);
    assert(sp_tools_hit_reset(14, 230) == 1);

    /* Photoshop top-to-bottom order: display row 0 = topmost layer (4), row 1 = (3). */
    assert(sp_layers_hit_row(14, 70, 59, 22, 0, 5, &row, &is_eye) == 1 && row == 4 && is_eye == 1);
    assert(sp_layers_hit_row(80, 90, 59, 22, 0, 5, &row, &is_eye) == 1 && row == 3 && is_eye == 0);
    assert(sp_layers_hit_footer_btn(12, 240, 256, &cmd) == 1 && cmd == SP_CMD_LAYER_NEW);
    assert(sp_history_hit_row(40, 42, 23, 18, 0, 4, &hidx) == 1 && hidx == 1);

    assert(sp_wire_parse_selection_outline(sel_json, strlen(sel_json), &sel) == 1);
    assert(sel.has_selection == 1 && sel.seg_count == 2);
    assert(sel.bounds[0] == 10 && sel.bounds[3] == 120);

    assert(sp_stream_kind_for_filename("photo.pcraft") == SP_STREAM_KIND_OPEN_PCRAFT);
    assert(sp_stream_kind_for_filename("photo.PNG") == SP_STREAM_KIND_OPEN_PNG);
    assert(sp_stream_kind_for_filename("photo.jpeg") == SP_STREAM_KIND_OPEN_JPEG);
    assert(sp_stream_kind_for_filename("photo.TIFF") == SP_STREAM_KIND_OPEN_TIFF);
    assert(sp_stream_kind_for_filename("photo.webp") == SP_STREAM_KIND_OPEN_WEBP);
    assert(sp_stream_kind_for_filename("photo.gif") == SP_STREAM_KIND_OPEN_GIF);
    assert(sp_stream_kind_for_filename("photo.bmp") == SP_STREAM_KIND_OPEN_BMP);
    assert(sp_stream_kind_for_filename("photo.psb") == SP_STREAM_KIND_OPEN_PSD);
}

int main(void)
{
    test_schema_paging_and_dialog_encoding();
    test_menus_real_m1_schema_limits();
    test_docwin_speedups_and_transforms();
    test_hit_testing_and_selection_outline();
    printf("test_sheepphoto_m2: ALL TESTS PASSED\n");
    return 0;
}
