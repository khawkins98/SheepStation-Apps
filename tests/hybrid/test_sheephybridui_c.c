#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "shui_dialog.h"
#include "shui_dock.h"
#include "shui_menu.h"
#include "shui_overlay.h"
#include "shui_types.h"

/* Static storage to mirror Classic Mac OS 9 PPC32 stack discipline. */
static ShuiManifest g_manifest;
static ShuiOverlay g_overlay;
static ShuiTreeState g_tree;
static ShuiDockContainerState g_dock;
static ShuiDialogState g_dialog;

static char *read_file_all(const char *path, size_t *out_len)
{
    FILE *fp = fopen(path, "rb");
    long sz;
    char *buf;
    size_t got;
    assert(fp != NULL);
    assert(fseek(fp, 0, SEEK_END) == 0);
    sz = ftell(fp);
    assert(sz >= 0 && sz < 1024 * 1024);
    assert(fseek(fp, 0, SEEK_SET) == 0);
    buf = (char *)malloc((size_t)sz + 1u);
    assert(buf != NULL);
    got = fread(buf, 1u, (size_t)sz, fp);
    fclose(fp);
    assert(got == (size_t)sz);
    buf[got] = '\0';
    if (out_len) *out_len = got;
    return buf;
}

static void write_le16(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)(v & 0xFFu);
    p[1] = (uint8_t)((v >> 8) & 0xFFu);
}

static void test_utf8_to_macroman(void)
{
    char out[64];
    size_t n;

    n = shui_utf8_to_macroman("More\xE2\x80\xA6", out, sizeof(out));
    assert(n == 5u);
    assert((unsigned char)out[0] == 'M');
    assert((unsigned char)out[4] == 0xC9u);
    assert(out[5] == '\0');

    n = shui_utf8_to_macroman("ASCII 123", out, sizeof(out));
    assert(n == 9u);
    assert(strcmp(out, "ASCII 123") == 0);

    /* Unmapped 4-byte emoji -> '?' without swallowing trailing ASCII. */
    n = shui_utf8_to_macroman("A\xF0\x9F\x98\x80Z", out, sizeof(out));
    assert(n == 3u);
    assert(strcmp(out, "A?Z") == 0);

    /* Malformed lead byte must not eat following ASCII. */
    n = shui_utf8_to_macroman("A\xC3Z", out, sizeof(out));
    assert(n == 3u);
    assert(strcmp(out, "A?Z") == 0);

    /* Truncation always NUL-terminates. */
    n = shui_utf8_to_macroman("Hello", out, 4u);
    assert(n == 3u);
    assert(strcmp(out, "Hel") == 0);

    /* NULL input safe. */
    n = shui_utf8_to_macroman(NULL, out, sizeof(out));
    assert(n == 0u);
    assert(out[0] == '\0');
}

static void test_ui_ops(void)
{
    ShuiUiOps ops;
    const char *empty = "{}";
    const char *custom =
        "{\"ui_ops\":{\"ui_manifest\":12,\"exec\":4,\"inspect\":20,"
        "\"doc_close\":9,\"thumbnail\":10,\"overlay\":11}}";
    const char *bad_key = "{\"ui_ops\":{\"bogus\":5}}";
    const char *bad_zero = "{\"ui_ops\":{\"exec\":0}}";
    const char *bad_high = "{\"ui_ops\":{\"exec\":70000}}";

    assert(shui_parse_ui_ops(NULL, 0u, &ops) == SHUI_OK);
    assert(ops.ui_manifest == 8u);
    assert(ops.exec == 3u);
    assert(ops.inspect == 17u);
    assert(ops.doc_close == 5u);
    assert(ops.thumbnail == 6u);
    assert(ops.overlay == 7u);

    assert(shui_parse_ui_ops(empty, strlen(empty), &ops) == SHUI_OK);
    assert(ops.ui_manifest == 8u && ops.inspect == 17u);

    assert(shui_parse_ui_ops(custom, strlen(custom), &ops) == SHUI_OK);
    assert(ops.ui_manifest == 12u);
    assert(ops.exec == 4u);
    assert(ops.inspect == 20u);
    assert(ops.doc_close == 9u);
    assert(ops.thumbnail == 10u);
    assert(ops.overlay == 11u);

    assert(shui_parse_ui_ops(bad_key, strlen(bad_key), &ops) == SHUI_ERR_UNKNOWN_UI_OP);
    assert(shui_parse_ui_ops(bad_zero, strlen(bad_zero), &ops) == SHUI_ERR_INVALID_UI_OP);
    assert(shui_parse_ui_ops(bad_high, strlen(bad_high), &ops) == SHUI_ERR_INVALID_UI_OP);

    {
        const char *nul_key = "{\"ui_ops\":{\"exec\\u0000x\":99}}";
        const char *dup_key = "{\"ui_ops\":{\"exec\":4,\"exec\":5}}";
        const char *dup_slot = "{\"ui_ops\":{\"exec\":9,\"inspect\":9}}";
        const char *def_col = "{\"ui_ops\":{\"exec\":8}}";
        assert(shui_parse_ui_ops(nul_key, strlen(nul_key), &ops) == SHUI_ERR_CAPS_INVALID);
        assert(shui_parse_ui_ops(dup_key, strlen(dup_key), &ops) == SHUI_ERR_CAPS_INVALID);
        assert(shui_parse_ui_ops(dup_slot, strlen(dup_slot), &ops) == SHUI_ERR_INVALID_UI_OP);
        assert(shui_parse_ui_ops(def_col, strlen(def_col), &ops) == SHUI_ERR_INVALID_UI_OP);
    }
}

static void test_bitmask(void)
{
    ShuiBitmask bm;
    const char *hex_json = "\"0x00010000000000000005\"";
    const char *arr_json = "[5, 2, \"0x8000000000000000\"]";
    const char *bad_hex = "\"not-hex\"";

    assert(shui_bitmask_parse_json(hex_json, strlen(hex_json), &bm) == SHUI_OK);
    assert(shui_bitmask_get(&bm, 0u) == 1);
    assert(shui_bitmask_get(&bm, 1u) == 0);
    assert(shui_bitmask_get(&bm, 2u) == 1);
    assert(shui_bitmask_get(&bm, 64u) == 1);
    assert(shui_bitmask_get(&bm, 65u) == 0);
    assert(shui_bitmask_get(&bm, 4095u) == 0);
    assert(shui_bitmask_get(&bm, 4096u) == 0);

    assert(shui_bitmask_parse_json(arr_json, strlen(arr_json), &bm) == SHUI_OK);
    assert(shui_bitmask_get(&bm, 0u) == 1);
    assert(shui_bitmask_get(&bm, 2u) == 1);
    assert(shui_bitmask_get(&bm, 65u) == 1);
    assert(shui_bitmask_get(&bm, 191u) == 1);
    assert(shui_bitmask_get(&bm, 190u) == 0);

    assert(shui_bitmask_parse_json(bad_hex, strlen(bad_hex), &bm) == SHUI_ERR_BITMASK_INVALID);
    shui_bitmask_set(&bm, 200u, 1);
    assert(shui_bitmask_get(&bm, 200u) == 1);
    shui_bitmask_set(&bm, 200u, 0);
    assert(shui_bitmask_get(&bm, 200u) == 0);
}

static void test_thumb_hdr(void)
{
    uint8_t *buf = (uint8_t *)calloc(1u, SHUI_THUMB_MAX_TOTAL_BYTES);
    ShuiThumbHdr hdr;
    assert(buf != NULL);

    /* Valid 1x1 (12 bytes) */
    write_le16(buf + 0, 1u);
    write_le16(buf + 2, 1u);
    write_le16(buf + 4, 0u);
    write_le16(buf + 6, 0u);
    assert(shui_thumb_decode_hdr(buf, 12u, &hdr) == SHUI_OK);
    assert(hdr.w == 1u && hdr.h == 1u && hdr.payload_bytes == 4u && hdr.total_bytes == 12u);

    /* Valid 64x64 with flags bits 0 and 1 (16392 bytes) */
    write_le16(buf + 0, 64u);
    write_le16(buf + 2, 64u);
    write_le16(buf + 4, 3u);
    write_le16(buf + 6, 0u);
    assert(shui_thumb_decode_hdr(buf, 16392u, &hdr) == SHUI_OK);
    assert(hdr.has_alpha == 1u && hdr.checkerboard_applied == 1u);

    /* Wrong length */
    assert(shui_thumb_decode_hdr(buf, 16391u, &hdr) == SHUI_ERR_THUMB_SIZE_MISMATCH);
    assert(shui_thumb_decode_hdr(buf, 8u, &hdr) == SHUI_ERR_THUMB_SIZE_MISMATCH);
    assert(shui_thumb_decode_hdr(buf, 4u, &hdr) == SHUI_ERR_THUMB_MALFORMED);

    /* Bad reserved flags bits 2..15 */
    write_le16(buf + 0, 16u);
    write_le16(buf + 2, 16u);
    write_le16(buf + 4, 0x0004u);
    write_le16(buf + 6, 0u);
    assert(shui_thumb_decode_hdr(buf, 8u + 16u * 16u * 4u, &hdr) == SHUI_ERR_THUMB_BAD_FLAGS);

    /* Nonzero reserved field */
    write_le16(buf + 4, 0u);
    write_le16(buf + 6, 1u);
    assert(shui_thumb_decode_hdr(buf, 8u + 16u * 16u * 4u, &hdr) == SHUI_ERR_THUMB_BAD_RESERVED);

    /* Out-of-bounds dimensions */
    write_le16(buf + 6, 0u);
    write_le16(buf + 0, 0u);
    assert(shui_thumb_decode_hdr(buf, 8u, &hdr) == SHUI_ERR_THUMB_BAD_DIM);
    write_le16(buf + 0, 65u);
    write_le16(buf + 2, 16u);
    assert(shui_thumb_decode_hdr(buf, 8u + 65u * 16u * 4u, &hdr) == SHUI_ERR_THUMB_BAD_DIM);
    write_le16(buf + 0, 16u);
    write_le16(buf + 2, 65u);
    assert(shui_thumb_decode_hdr(buf, 8u + 16u * 65u * 4u, &hdr) == SHUI_ERR_THUMB_BAD_DIM);

    free(buf);
}

static void test_valid_fixtures_and_chrome(void)
{
    size_t len = 0;
    char *raw;
    char err[128];
    uint32_t widget_mask = 0u;
    uint16_t i;
    const ShuiMenuItem *mi;
    const ShuiMenu *found_m = NULL;
    uint16_t found_idx = 0u;
    ShuiBitmask en, ck;
    ShuiToolbarState tb;
    ShuiTreeNode n;
    ShuiDocTabStrip dt;
    ShuiTaskBarContext ctx;
    ShuiRect r, ir;
    int zone = 0, src = -1, dst = -1, slot;
    uint32_t cmd = 0u;
    char skey = '\0';
    uint8_t smods = 0u;

    /* 1. valid_editor_workspace.json exercises all 18 widgets */
    raw = read_file_all("apps/SheepPhoto/ui/fixtures/valid_editor_workspace.json", &len);
    assert(shui_parse_manifest(raw, len, &g_manifest, err, sizeof(err)) == SHUI_OK);
    free(raw);

    assert(strcmp(g_manifest.ui_version, "1.0") == 0);
    assert(g_manifest.top_menu_count == 3u);
    assert(g_manifest.menu_count == 4u); /* 3 top + 1 Export submenu */
    assert(shui_menu_validate_all(&g_manifest) == 1);
    assert(SHUI_POPUP_FLYOUT_ID == 950);

    for (i = 0; i < g_manifest.widget_count; ++i) {
        widget_mask |= (1u << g_manifest.widgets[i].type);
    }
    assert(widget_mask == ((1u << 18) - 1u));

    /* Verify UTF-8 -> MacRoman ellipsis on File > New Canvas... */
    mi = shui_menu_find_item_by_cmd(&g_manifest, 1001u, &found_m, &found_idx);
    assert(mi != NULL && found_m != NULL && found_m->menu_id == 129 && found_idx == 0u);
    assert((unsigned char)mi->label[strlen(mi->label) - 1u] == 0xC9u);
    assert(shui_menu_lookup_cmd(&g_manifest, 140, 2) == 1011u);
    assert(shui_menu_parse_shortcut("Shift+S", &skey, &smods) == 1);
    assert(skey == 'S' && smods == SHUI_MOD_SHIFT);

    /* Bitmask-driven menu enable/check */
    memset(&en, 0, sizeof(en));
    memset(&ck, 0, sizeof(ck));
    shui_bitmask_set(&en, 1u, 1);
    shui_bitmask_set(&ck, 0u, 1);
    mi = shui_menu_find_item_by_cmd(&g_manifest, 3003u, NULL, NULL);
    assert(mi != NULL);
    assert(shui_menu_item_enabled(mi, &en, 0) == 1);
    assert(shui_menu_item_checked(mi, &ck) == 1);
    mi = shui_menu_find_item_by_cmd(&g_manifest, 2001u, NULL, NULL);
    assert(mi != NULL && shui_menu_item_enabled(mi, &en, 1) == 0);

    /* Flyout toolbar */
    shui_toolbar_init(&tb, &g_manifest, 10, 20);
    assert(tb.columns == 2 && tb.group_count == 4);
    assert(shui_toolbar_should_open_flyout(&tb, 1) == 1);
    assert(shui_toolbar_should_open_flyout(&tb, 2) == 0);
    r = shui_toolbar_slot_rect(&tb, 1);
    assert(shui_toolbar_hit_test(&tb, r.x + 4, r.y + 4) == 1);
    assert(shui_toolbar_select_tool_id(&tb, &g_manifest, "tool_stroke") == 1);
    assert(strcmp(shui_toolbar_active_tool(&tb, &g_manifest)->id, "tool_stroke") == 0);
    assert(shui_toolbar_handle_shift_key(&tb, &g_manifest, 'B') == 1);
    assert(strcmp(shui_toolbar_active_tool(&tb, &g_manifest)->id, "tool_line") == 0);
    assert(shui_toolbar_cycle_group(&tb, 1) == 2);
    assert(strcmp(shui_toolbar_active_tool(&tb, &g_manifest)->id, "tool_curve") == 0);
    assert(shui_toolbar_cycle_group(&tb, 1) == 0);

    /* Tabbed right-dock container */
    shui_dock_init(&g_dock, &g_manifest);
    assert(g_dock.group_count == 3);
    assert(shui_dock_find_group(&g_dock, "dock_primary") == 0);
    assert(g_dock.groups[0].panel_count == 2u);
    r = shui_dock_tab_rect(&g_dock.groups[0], 1);
    assert(shui_dock_hit_tab(&g_dock.groups[0], r.x + 5, r.y + 5) == 1);
    assert(shui_dock_switch_tab(&g_dock.groups[0], 1) == 1);
    assert(strcmp(shui_dock_active_panel(&g_dock.groups[0], &g_manifest)->id, "panel_color") == 0);

    /* Thumbnail TreeList: <= 32x32 thumb, hit zones, drag-reorder, rename */
    r.x = 0; r.y = 0; r.w = 220; r.h = 160;
    shui_tree_init(&g_tree, r, 40);
    assert(g_tree.thumb_size <= 32);
    for (i = 0; i < 3; ++i) {
        memset(&n, 0, sizeof(n));
        n.id = (uint64_t)(i + 1u);
        snprintf(n.label, sizeof(n.label), "Node %u", (unsigned)i);
        n.visible = 1u;
        n.has_mask = (i == 1u) ? 1u : 0u;
        n.has_thumb = 1u;
        assert(shui_tree_set_node(&g_tree, (int)i, &n) == 1);
    }
    ir = shui_tree_eye_rect(&g_tree, 1);
    assert(shui_tree_hit_test(&g_tree, ir.x + 2, ir.y + 2, &zone) == 1 && zone == SHUI_TREE_HIT_EYE);
    ir = shui_tree_thumb_rect(&g_tree, 1);
    assert(ir.w <= 32 && ir.h <= 32);
    assert(shui_tree_hit_test(&g_tree, ir.x + 2, ir.y + 2, &zone) == 1 && zone == SHUI_TREE_HIT_THUMB);
    ir = shui_tree_badge_rect(&g_tree, 1);
    assert(shui_tree_hit_test(&g_tree, ir.x + 2, ir.y + 2, &zone) == 1 && zone == SHUI_TREE_HIT_BADGE);

    /* Drag Node 0 to bottom (past Node 2) */
    ir = shui_tree_row_rect(&g_tree, 0);
    assert(shui_tree_drag_begin(&g_tree, ir.x + 120, ir.y + 20) == 1);
    assert(shui_tree_drag_update(&g_tree, 100, 130) == 3);
    assert(shui_tree_drag_commit(&g_tree, &src, &dst) == 1);
    assert(src == 0 && dst == 2);
    assert(g_tree.nodes[2].id == 1u && g_tree.nodes[0].id == 2u);

    /* Inline rename with UTF-8 ellipsis */
    assert(shui_tree_rename_begin(&g_tree, 0) == 1);
    assert(shui_tree_rename_commit(&g_tree, "Renamed\xE2\x80\xA6") == 1);
    assert((unsigned char)g_tree.nodes[0].label[7] == 0xC9u);
    assert(shui_tree_rename_begin(&g_tree, 0) == 1);
    shui_tree_rename_cancel(&g_tree);
    assert(g_tree.renaming == 0);

    /* Document Tab Strip (max 4 slots) */
    r.x = 0; r.y = 0; r.w = 400; r.h = 24;
    shui_doctabs_init(&dt, r, 4, 1, 1);
    assert(shui_doctabs_open(&dt, 10u, "Doc A", 0) == 0);
    assert(shui_doctabs_open(&dt, 11u, "Doc B", 1) == 1);
    assert(shui_doctabs_open(&dt, 12u, "Doc C", 0) == 2);
    assert(shui_doctabs_open(&dt, 13u, "Doc D", 0) == 3);
    assert(shui_doctabs_open(&dt, 14u, "Doc E", 0) == -1);
    assert(shui_doctabs_count(&dt) == 4);
    assert(shui_doctabs_set_dirty(&dt, 0, 1) == 1);
    ir = shui_doctabs_dirty_rect(&dt, 0);
    assert(ir.w > 0 && ir.h > 0);
    ir = shui_doctabs_close_rect(&dt, 1);
    assert(shui_doctabs_hit_test(&dt, ir.x + 2, ir.y + 2, &zone) == 1 && zone == SHUI_DOCTAB_HIT_CLOSE);
    slot = shui_doctabs_close(&dt, 3);
    assert(slot == 1 && dt.active_slot == 0 && shui_doctabs_count(&dt) == 3);

    /* Contextual Task Bar */
    memset(&ctx, 0, sizeof(ctx));
    ctx.has_selection = 0u;
    r.x = 0; r.y = 0; r.w = 300; r.h = 28;
    assert(shui_taskbar_hit_test(&g_manifest, &ctx, r, 10, 10, &cmd) == -1);
    ctx.has_selection = 1u;
    ir = shui_taskbar_item_rect(r, 1, 3);
    assert(shui_taskbar_hit_test(&g_manifest, &ctx, r, ir.x + 5, ir.y + 5, &cmd) == 1);
    assert(cmd == 7002u);
    assert(shui_taskbar_eval_context("always", &ctx) == 1);
    snprintf(ctx.custom[0].key, sizeof(ctx.custom[0].key), "grid_mode");
    ctx.custom[0].value = 1u;
    ctx.custom_count = 1;
    assert(shui_taskbar_eval_context("custom:grid_mode", &ctx) == 1);
    assert(shui_taskbar_eval_context("custom:other", &ctx) == 0);

    /* 2. valid_minimal_nonphoto.json */
    raw = read_file_all("apps/SheepPhoto/ui/fixtures/valid_minimal_nonphoto.json", &len);
    assert(shui_parse_manifest(raw, len, &g_manifest, err, sizeof(err)) == SHUI_OK);
    free(raw);
    assert(g_manifest.top_menu_count == 2u);
    assert(g_manifest.doc_tabs.max_slots == 4u);
    assert(shui_menu_validate_all(&g_manifest) == 1);
}

static void collect_cmds_recursive(
    const ShuiManifest *m,
    const ShuiMenu *menu,
    uint32_t *out_cmds,
    size_t *out_count,
    size_t cap)
{
    uint16_t j;
    assert(menu->item_count <= SHUI_MENU_MAX_ITEMS);
    assert(menu->menu_id >= SHUI_MENU_ID_MIN && menu->menu_id <= SHUI_MENU_ID_MAX);
    for (j = 0; j < menu->item_count; ++j) {
        const ShuiMenuItem *it = &m->menu_items[menu->item_start + j];
        if (it->kind == SHUI_MENU_KIND_SUBMENU) {
            const ShuiMenu *sub = shui_menu_find_by_id(m, it->submenu_id);
            assert(sub != NULL);
            collect_cmds_recursive(m, sub, out_cmds, out_count, cap);
        } else if (it->kind == SHUI_MENU_KIND_ITEM) {
            assert(*out_count < cap);
            out_cmds[(*out_count)++] = it->cmd;
        }
    }
}

static void test_menu_auto_split(void)
{
    char *json = (char *)malloc(16384u);
    size_t pos = 0;
    int i;
    uint32_t cmds[128];
    size_t cmd_count = 0;
    char err[128];
    const ShuiMenuItem *last;
    char long_parent[64];

    assert(json != NULL);

    /* Case A: separator at index 25 splits into 25 + More\xC9 (26 items), 70 items total */
    pos += (size_t)snprintf(json + pos, 16384u - pos,
        "{\"ui_version\":\"1.0\",\"app_id\":\"org.test.split\","
        "\"app_name\":\"SplitTest\",\"menus\":[{\"id\":\"m_big\",\"label\":\"Big\","
        "\"menu_id\":129,\"items\":[");
    for (i = 1; i <= 70; ++i) {
        if (i > 1) json[pos++] = ',';
        pos += (size_t)snprintf(json + pos, 16384u - pos,
            "{\"id\":\"it_%d\",\"label\":\"Cmd %d\",\"kind\":\"item\",\"cmd\":%d}",
            i, i, i);
        if (i == 25) {
            pos += (size_t)snprintf(json + pos, 16384u - pos,
                ",{\"id\":\"sep_25\",\"label\":\"-\",\"kind\":\"separator\"}");
        }
    }
    /* Deliberately place menu_auto_split AFTER menus to test deferred parsing. */
    pos += (size_t)snprintf(json + pos, 16384u - pos,
        "]}],\"menu_auto_split\":true}");

    assert(shui_parse_manifest(json, pos, &g_manifest, err, sizeof(err)) == SHUI_OK);
    assert(shui_menu_validate_all(&g_manifest) == 1);
    assert(g_manifest.menus[0].item_count == 26u);
    last = &g_manifest.menu_items[g_manifest.menus[0].item_start + 25u];
    assert(last->kind == SHUI_MENU_KIND_SUBMENU);
    assert(strcmp(last->id, "m_big__more_1") == 0);
    assert(strcmp(last->label, "More\xC9") == 0);

    collect_cmds_recursive(&g_manifest, &g_manifest.menus[0], cmds, &cmd_count, 128u);
    assert(cmd_count == 70u);
    for (i = 0; i < 70; ++i) {
        assert(cmds[i] == (uint32_t)(i + 1));
    }

    /* Case B: no separator in 20..29 (separator only at index 30) -> fallback split at 30.
       Use a 63-byte submenu item id (valid per 1..64 byte cap) to exercise truncation+hash. */
    memcpy(long_parent, "menu_", 5u);
    memset(long_parent + 5, 'x', 58u);
    long_parent[63] = '\0';
    pos = 0;
    pos += (size_t)snprintf(json + pos, 16384u - pos,
        "{\"ui_version\":\"1.0\",\"app_id\":\"org.test.long\","
        "\"app_name\":\"LongTest\",\"menu_auto_split\":true,"
        "\"menus\":[{\"id\":\"m_root\",\"label\":\"Root\",\"items\":["
        "{\"id\":\"%s\",\"label\":\"Long\",\"kind\":\"submenu\",\"items\":[", long_parent);
    for (i = 1; i <= 65; ++i) {
        if (i > 1) json[pos++] = ',';
        pos += (size_t)snprintf(json + pos, 16384u - pos,
            "{\"id\":\"i_%d\",\"label\":\"Item %d\",\"kind\":\"item\",\"cmd\":%d}",
            i, i, i);
        if (i == 30) {
            pos += (size_t)snprintf(json + pos, 16384u - pos,
                ",{\"id\":\"sep_30\",\"label\":\"-\",\"kind\":\"separator\"}");
        }
    }
    pos += (size_t)snprintf(json + pos, 16384u - pos, "]}]}]}");

    assert(shui_parse_manifest(json, pos, &g_manifest, err, sizeof(err)) == SHUI_OK);
    assert(shui_menu_validate_all(&g_manifest) == 1);
    assert(g_manifest.menus[1].item_count == 31u);
    for (i = 0; i < (int)g_manifest.menu_item_count; ++i) {
        assert(strlen(g_manifest.menu_items[i].id) <= 64u);
    }
    for (i = 0; i < (int)g_manifest.menu_count; ++i) {
        assert(strlen(g_manifest.menus[i].id) <= 64u);
    }
    cmd_count = 0;
    collect_cmds_recursive(&g_manifest, &g_manifest.menus[0], cmds, &cmd_count, 128u);
    assert(cmd_count == 65u);

    free(json);
}

static void test_invalid_manifests(void)
{
    size_t len = 0;
    char *raw;
    char err[128];

    const char *bad_ver =
        "{\"ui_version\":\"2.0\",\"app_id\":\"a.b\",\"app_name\":\"A\","
        "\"menus\":[{\"id\":\"m\",\"label\":\"M\",\"items\":"
        "[{\"id\":\"q\",\"label\":\"Q\",\"kind\":\"item\",\"cmd\":32767}]}]}";
    const char *bad_apple =
        "{\"ui_version\":\"1.0\",\"app_id\":\"a.b\",\"app_name\":\"A\","
        "\"menus\":[{\"id\":\"m\",\"label\":\"M\",\"menu_id\":128,\"items\":"
        "[{\"id\":\"q\",\"label\":\"Q\",\"kind\":\"item\",\"cmd\":32767}]}]}";
    const char *bad_nan =
        "{\"ui_version\":\"1.0\",\"app_id\":\"a.b\",\"app_name\":\"A\","
        "\"menus\":[{\"id\":\"m\",\"label\":\"M\",\"items\":"
        "[{\"id\":\"q\",\"label\":\"Q\",\"kind\":\"item\",\"cmd\":32767}]}],"
        "\"dock_panels\":[{\"id\":\"p\",\"title\":\"P\",\"tab_group\":\"g\","
        "\"widgets\":[{\"id\":\"s\",\"type\":\"slider\",\"min\":0,\"max\":NaN}]}]}";
    const char *bad_popup_dup =
        "{\"ui_version\":\"1.0\",\"app_id\":\"a.b\",\"app_name\":\"A\","
        "\"menus\":[{\"id\":\"m\",\"label\":\"M\",\"items\":"
        "[{\"id\":\"q\",\"label\":\"Q\",\"kind\":\"item\",\"cmd\":32767}]}],"
        "\"dock_panels\":[{\"id\":\"p\",\"title\":\"P\",\"tab_group\":\"g\","
        "\"widgets\":["
        "{\"id\":\"p1\",\"type\":\"popup\",\"popup_menu_id\":900,\"options\":[{\"value\":\"a\",\"label\":\"A\"}]},"
        "{\"id\":\"p2\",\"type\":\"popup\",\"popup_menu_id\":900,\"options\":[{\"value\":\"b\",\"label\":\"B\"}]}"
        "]}]}";

    raw = read_file_all("apps/SheepPhoto/ui/fixtures/invalid_missing_version.json", &len);
    assert(shui_parse_manifest(raw, len, &g_manifest, err, sizeof(err)) == SHUI_ERR_MISSING_VERSION);
    free(raw);

    raw = read_file_all("apps/SheepPhoto/ui/fixtures/invalid_menu_overflow.json", &len);
    assert(shui_parse_manifest(raw, len, &g_manifest, err, sizeof(err)) == SHUI_ERR_MENU_OVERFLOW);
    free(raw);

    raw = read_file_all("apps/SheepPhoto/ui/fixtures/invalid_unknown_widget.json", &len);
    assert(shui_parse_manifest(raw, len, &g_manifest, err, sizeof(err)) == SHUI_ERR_UNKNOWN_WIDGET);
    free(raw);

    assert(shui_parse_manifest(bad_ver, strlen(bad_ver), &g_manifest, err, sizeof(err)) ==
           SHUI_ERR_UNSUPPORTED_VERSION);
    assert(shui_parse_manifest(bad_apple, strlen(bad_apple), &g_manifest, err, sizeof(err)) ==
           SHUI_ERR_MENU_ID_RESERVED);
    assert(shui_parse_manifest(bad_nan, strlen(bad_nan), &g_manifest, err, sizeof(err)) ==
           SHUI_ERR_JSON_NON_FINITE);
    assert(shui_parse_manifest(bad_popup_dup, strlen(bad_popup_dup), &g_manifest, err, sizeof(err)) ==
           SHUI_ERR_POPUP_ID_COLLISION);

    {
        const char *bad_nul =
            "{\"ui_version\":\"1.0\\u0000evil\",\"app_id\":\"a.b\",\"app_name\":\"A\","
            "\"menus\":[{\"id\":\"m\",\"label\":\"M\",\"items\":"
            "[{\"id\":\"q\",\"label\":\"Q\",\"kind\":\"item\",\"cmd\":32767}]}]}";
        const char *bad_popup_950 =
            "{\"ui_version\":\"1.0\",\"app_id\":\"a.b\",\"app_name\":\"A\","
            "\"menus\":[{\"id\":\"m\",\"label\":\"M\",\"items\":"
            "[{\"id\":\"q\",\"label\":\"Q\",\"kind\":\"item\",\"cmd\":32767}]}],"
            "\"dock_panels\":[{\"id\":\"p\",\"title\":\"P\",\"tab_group\":\"g\","
            "\"widgets\":[{\"id\":\"p1\",\"type\":\"popup\",\"popup_menu_id\":950,"
            "\"options\":[{\"value\":\"a\",\"label\":\"A\"}]}]}]}";
        assert(shui_parse_manifest(bad_nul, strlen(bad_nul), &g_manifest, err, sizeof(err)) ==
               SHUI_ERR_JSON_SYNTAX);
        assert(shui_parse_manifest(bad_popup_950, strlen(bad_popup_950), &g_manifest, err, sizeof(err)) ==
               SHUI_ERR_POPUP_ID_COLLISION);
    }
}

static int approx_eq(double a, double b, double eps)
{
    return fabs(a - b) <= eps;
}

static void test_overlay_parse_valid_and_reject(void)
{
    size_t len = 0u;
    char *raw;
    char *big;
    size_t pos = 0u;
    int i;

    /* 1. valid_overlay.json exercises every OP_OVERLAY section. */
    raw = read_file_all("apps/SheepPhoto/ui/fixtures/valid_overlay.json", &len);
    assert(shui_overlay_parse(&g_overlay, raw, len) == SHUI_OVL_OK);
    free(raw);

    assert(g_overlay.has_version == 1u && strcmp(g_overlay.version, "1.0") == 0);
    assert(g_overlay.has_doc_handle == 1u && g_overlay.doc_handle == 1u);
    assert(g_overlay.has_doc_rev == 1u && g_overlay.doc_rev == 7u);

    assert(g_overlay.guide_count == 2u);
    assert(g_overlay.guides[0].axis == 'h' && approx_eq(g_overlay.guides[0].pos, 120.5, 1e-9));
    assert(g_overlay.guides[0].has_color == 1u && g_overlay.guides[0].color_rgb == 0x0088FFu);
    assert(g_overlay.guides[0].locked == 0u);
    assert(g_overlay.guides[1].axis == 'v' && approx_eq(g_overlay.guides[1].pos, 320.0, 1e-9));
    assert(g_overlay.guides[1].locked == 1u);

    assert(g_overlay.grid.present == 1u && g_overlay.grid.enabled == 1u);
    assert(approx_eq(g_overlay.grid.step_x, 32.0, 1e-9));
    assert(approx_eq(g_overlay.grid.step_y, 32.0, 1e-9));
    assert(g_overlay.grid.subdivisions == 4u);
    assert(g_overlay.grid.has_color == 1u && g_overlay.grid.color_rgb == 0xCCCCCCu);

    assert(g_overlay.transform_box.present == 1u);
    assert(approx_eq(g_overlay.transform_box.corners[0][0], 40.0, 1e-9));
    assert(approx_eq(g_overlay.transform_box.corners[0][1], 50.0, 1e-9));
    assert(approx_eq(g_overlay.transform_box.corners[2][0], 240.0, 1e-9));
    assert(approx_eq(g_overlay.transform_box.corners[2][1], 190.0, 1e-9));
    assert(g_overlay.transform_box.has_pivot == 1u);
    assert(approx_eq(g_overlay.transform_box.pivot[0], 140.0, 1e-9));
    assert(approx_eq(g_overlay.transform_box.pivot[1], 120.0, 1e-9));
    assert(g_overlay.transform_box.show_handles == 1u);

    assert(g_overlay.path_count == 1u && g_overlay.total_seg_count == 4u);
    assert(strcmp(g_overlay.paths[0].id, "path_main") == 0);
    assert(g_overlay.paths[0].closed == 1u);
    assert(g_overlay.paths[0].style == SHUI_PATH_STYLE_SOLID);
    assert(g_overlay.paths[0].color_rgb == 0x222222u);
    assert(g_overlay.segs[0].kind == SHUI_SEG_MOVE);
    assert(g_overlay.segs[1].kind == SHUI_SEG_LINE);
    assert(g_overlay.segs[2].kind == SHUI_SEG_CUBIC);
    assert(g_overlay.segs[3].kind == SHUI_SEG_QUAD);

    assert(g_overlay.clone_source.present == 1u && g_overlay.clone_source.active == 1u);
    assert(approx_eq(g_overlay.clone_source.x, 200.0, 1e-9));
    assert(approx_eq(g_overlay.clone_source.y, 150.0, 1e-9));
    assert(g_overlay.clone_source.has_radius == 1u &&
           approx_eq(g_overlay.clone_source.radius, 18.0, 1e-9));
    assert(g_overlay.clone_source.aligned == 1u);

    assert(g_overlay.selection_bounds.present == 1u &&
           g_overlay.selection_bounds.empty == 0u);
    assert(approx_eq(g_overlay.selection_bounds.w, 200.0, 1e-9));
    assert(approx_eq(g_overlay.selection_bounds.h, 140.0, 1e-9));
    assert(g_overlay.selection_bounds.seg_count == 4u);

    /* 2. invalid_bad_overlay.json (1e309 overflow -> OVERLAY_NON_FINITE). */
    raw = read_file_all("apps/SheepPhoto/ui/fixtures/invalid_bad_overlay.json", &len);
    assert(shui_overlay_parse(&g_overlay, raw, len) == SHUI_OVL_ERR_NON_FINITE);
    free(raw);

    /* 3. Non-finite literals (NaN, Infinity, -Infinity). */
    {
        const char *nan_j = "{\"guides\":[{\"axis\":\"h\",\"pos\":NaN}]}";
        const char *inf_j = "{\"guides\":[{\"axis\":\"v\",\"pos\":Infinity}]}";
        const char *ninf_j = "{\"guides\":[{\"axis\":\"v\",\"pos\":-Infinity}]}";
        const char *skip_nan = "{\"extra\":NaN}";
        const char *bad_ver = "{\"version\":\"2.0\"}";
        assert(shui_overlay_parse(&g_overlay, nan_j, strlen(nan_j)) == SHUI_OVL_ERR_NON_FINITE);
        assert(shui_overlay_parse(&g_overlay, inf_j, strlen(inf_j)) == SHUI_OVL_ERR_NON_FINITE);
        assert(shui_overlay_parse(&g_overlay, ninf_j, strlen(ninf_j)) == SHUI_OVL_ERR_NON_FINITE);
        assert(shui_overlay_parse(&g_overlay, skip_nan, strlen(skip_nan)) == SHUI_OVL_ERR_NON_FINITE);
        assert(shui_overlay_parse(&g_overlay, bad_ver, strlen(bad_ver)) == SHUI_OVL_ERR_BAD_VERSION);
    }

    /* 4. Embedded \u0000 rejected in parsed and skipped fields. */
    {
        const char *nul_id =
            "{\"paths\":[{\"id\":\"a\\u0000b\",\"closed\":false,\"segments\":[]}]}";
        const char *nul_skip = "{\"note\":\"ok\\u0000bad\"}";
        const char *nul_key = "{\"k\\u0000ey\":1}";
        assert(shui_overlay_parse(&g_overlay, nul_id, strlen(nul_id)) == SHUI_OVL_ERR_JSON_SYNTAX);
        assert(shui_overlay_parse(&g_overlay, nul_skip, strlen(nul_skip)) == SHUI_OVL_ERR_JSON_SYNTAX);
        assert(shui_overlay_parse(&g_overlay, nul_key, strlen(nul_key)) == SHUI_OVL_ERR_JSON_SYNTAX);
    }

    /* 5. > 64 guides rejected with SHUI_OVL_ERR_ELEMENT_CAP. */
    big = (char *)malloc(70000u);
    assert(big != NULL);
    pos = (size_t)snprintf(big, 70000u, "{\"guides\":[");
    for (i = 0; i < 65; ++i) {
        if (i > 0) big[pos++] = ',';
        pos += (size_t)snprintf(big + pos, 70000u - pos,
                                "{\"axis\":\"h\",\"pos\":%d}", i);
    }
    pos += (size_t)snprintf(big + pos, 70000u - pos, "]}");
    assert(shui_overlay_parse(&g_overlay, big, pos) == SHUI_OVL_ERR_ELEMENT_CAP);

    /* 6. > 65536 B payload rejected with SHUI_OVL_ERR_SIZE_CAP. */
    memset(big, ' ', 65537u);
    big[0] = '{';
    big[65536] = '}';
    assert(shui_overlay_parse(&g_overlay, big, 65537u) == SHUI_OVL_ERR_SIZE_CAP);
    free(big);

    /* 7. Oversized path count (> 32), missing path id, and bad grid/pts. */
    {
        const char *bad_grid = "{\"grid\":{\"enabled\":true,\"step_x\":0,\"step_y\":16}}";
        const char *bad_sub = "{\"grid\":{\"enabled\":true,\"step_x\":16,\"step_y\":16,\"subdivisions\":17}}";
        const char *bad_pts = "{\"paths\":[{\"id\":\"p1\",\"closed\":false,\"segments\":[{\"kind\":\"cubic\",\"pts\":[1,2,3,4]}]}]}";
        const char *no_id = "{\"paths\":[{\"closed\":false,\"segments\":[{\"kind\":\"move\",\"pts\":[0,0]}]}]}";
        assert(shui_overlay_parse(&g_overlay, bad_grid, strlen(bad_grid)) == SHUI_OVL_ERR_MALFORMED);
        assert(shui_overlay_parse(&g_overlay, bad_sub, strlen(bad_sub)) == SHUI_OVL_ERR_MALFORMED);
        assert(shui_overlay_parse(&g_overlay, bad_pts, strlen(bad_pts)) == SHUI_OVL_ERR_MALFORMED);
        assert(shui_overlay_parse(&g_overlay, no_id, strlen(no_id)) == SHUI_OVL_ERR_MALFORMED);
    }
}

static void test_overlay_gestures_and_shortcuts(void)
{
    ShuiTransformBox tb, zero_tb;
    ShuiTransformDelta d;
    ShuiGestureState gs;
    double hx = 0.0, hy = 0.0, sx = 0.0, sy = 0.0;
    double bx = 0.0, by = 0.0;
    uint8_t snap;
    int i;
    size_t len = 0u;
    char *raw;

    /* Load valid_overlay.json for guide/grid snap and transform_box tests. */
    raw = read_file_all("apps/SheepPhoto/ui/fixtures/valid_overlay.json", &len);
    assert(shui_overlay_parse(&g_overlay, raw, len) == SHUI_OVL_OK);
    free(raw);

    /* All 8 handles + interior move + rotation ring + outside. */
    tb = g_overlay.transform_box;
    for (i = 0; i < 8; ++i) {
        assert(shui_tbox_handle_point(&tb, i, &hx, &hy) == 1);
        assert(shui_tbox_hit_test(&tb, hx, hy, 5.0, 18.0) == i);
    }
    assert(shui_tbox_hit_test(&tb, 140.0, 120.0, 5.0, 18.0) == SHUI_TBOX_HIT_MOVE);
    assert(shui_tbox_hit_test(&tb, 30.0, 40.0, 5.0, 18.0) == SHUI_TBOX_HIT_ROTATE);
    assert(shui_tbox_hit_test(&tb, 500.0, 500.0, 5.0, 18.0) == SHUI_TBOX_HIT_NONE);

    /* Move delta. */
    assert(shui_tbox_drag_update(&tb, SHUI_TBOX_HIT_MOVE, 100.0, 100.0, 125.0, 80.0, &d) == 1);
    assert(approx_eq(d.dx, 25.0, 1e-9) && approx_eq(d.dy, -20.0, 1e-9));
    assert(approx_eq(d.sx, 1.0, 1e-9) && approx_eq(d.sy, 1.0, 1e-9));

    /* Scale delta (BR corner: width 200 -> 300 = 1.5, height 140 -> 210 = 1.5). */
    assert(shui_tbox_drag_update(&tb, SHUI_TBOX_HIT_BR, 240.0, 190.0, 340.0, 260.0, &d) == 1);
    assert(approx_eq(d.sx, 1.5, 1e-9) && approx_eq(d.sy, 1.5, 1e-9));

    /* Singular collapse clamped to SHUI_TBOX_MIN_SCALE. */
    assert(shui_tbox_drag_update(&tb, SHUI_TBOX_HIT_BR, 240.0, 190.0, -200.0, -200.0, &d) == 1);
    assert(approx_eq(d.sx, SHUI_TBOX_MIN_SCALE, 1e-9));
    assert(approx_eq(d.sy, SHUI_TBOX_MIN_SCALE, 1e-9));

    /* Rotation delta (+90 deg around pivot (140, 120)). */
    assert(shui_tbox_drag_update(&tb, SHUI_TBOX_HIT_ROTATE, 240.0, 120.0, 140.0, 220.0, &d) == 1);
    assert(approx_eq(d.angle_deg, 90.0, 1e-6));

    /* Zero-size transform box guard (no div-by-zero or NaN). */
    memset(&zero_tb, 0, sizeof(zero_tb));
    zero_tb.present = 1u;
    for (i = 0; i < 4; ++i) {
        zero_tb.corners[i][0] = 50.0;
        zero_tb.corners[i][1] = 50.0;
    }
    assert(shui_tbox_drag_update(&zero_tb, SHUI_TBOX_HIT_BR, 50.0, 50.0, 90.0, 90.0, &d) == 1);
    assert(isfinite(d.sx) && isfinite(d.sy) && isfinite(d.angle_deg));
    assert(approx_eq(d.sx, 1.0, 1e-9) && approx_eq(d.sy, 1.0, 1e-9));

    /* NaN and overflow (1e200) corner guards in point_in_quad / hit test. */
    {
        ShuiTransformBox bad_tb = tb;
        bad_tb.corners[0][0] = NAN;
        assert(shui_tbox_hit_test(&bad_tb, 140.0, 120.0, 5.0, 18.0) == SHUI_TBOX_HIT_NONE);

        bad_tb = tb;
        bad_tb.corners[0][0] = -1e200; bad_tb.corners[0][1] = -1e200;
        bad_tb.corners[1][0] =  1e200; bad_tb.corners[1][1] = -1e200;
        bad_tb.corners[2][0] =  1e200; bad_tb.corners[2][1] =  1e200;
        bad_tb.corners[3][0] = -1e200; bad_tb.corners[3][1] =  1e200;
        assert(shui_tbox_hit_test(&bad_tb, 0.0, 0.0, 5.0, 18.0) == SHUI_TBOX_HIT_NONE);
    }

    /* MOVE delta overflow rejected cleanly without returning non-finite dx/dy. */
    assert(shui_tbox_drag_update(&tb, SHUI_TBOX_HIT_MOVE, -1e308, 0.0, 1e308, 0.0, &d) == 0);
    assert(isfinite(d.dx) && isfinite(d.dy) && approx_eq(d.dx, 0.0, 1e-9));
    assert(shui_tbox_drag_update(&tb, SHUI_TBOX_HIT_MOVE, 0.0, -1e308, 0.0, 1e308, &d) == 0);
    assert(isfinite(d.dx) && isfinite(d.dy) && approx_eq(d.dy, 0.0, 1e-9));

    /* Guide & grid snapping (guides: h=120.5, v=320.0; grid step 32 / 4 = 8). */
    snap = shui_snap_point(&g_overlay, 318.0, 122.0, 4.0, &sx, &sy);
    assert(snap == (SHUI_SNAP_X | SHUI_SNAP_Y));
    assert(approx_eq(sx, 320.0, 1e-9));
    assert(approx_eq(sy, 120.5, 1e-9));

    snap = shui_snap_point(&g_overlay, 17.5, 23.0, 2.0, &sx, &sy);
    assert(snap == (SHUI_SNAP_X | SHUI_SNAP_Y));
    assert(approx_eq(sx, 16.0, 1e-9));
    assert(approx_eq(sy, 24.0, 1e-9));

    /* Outside snap tolerance stays unchanged. */
    snap = shui_snap_point(&g_overlay, 20.0, 20.0, 1.0, &sx, &sy);
    assert(snap == SHUI_SNAP_NONE);
    assert(approx_eq(sx, 20.0, 1e-9) && approx_eq(sy, 20.0, 1e-9));

    /* Spring-loaded keys across all 9 gesture modes. */
    for (i = (int)SHUI_GESTURE_POINT; i <= (int)SHUI_GESTURE_NONE; ++i) {
        shui_gesture_init(&gs, (ShuiGestureMode)i);
        assert(gs.active_mode == (ShuiGestureMode)i);
        assert(shui_gesture_spring_down(&gs, SHUI_SPRING_OPT) == SHUI_GESTURE_POINT);
        assert(shui_gesture_spring_down(&gs, SHUI_SPRING_SPACE) == SHUI_GESTURE_PAN);
        assert(shui_gesture_spring_up(&gs, SHUI_SPRING_SPACE) == SHUI_GESTURE_POINT);
        assert(shui_gesture_spring_up(&gs, SHUI_SPRING_OPT) == (ShuiGestureMode)i);
    }

    /* '[' / ']' brush size step and '1'..'0' opacity keys. */
    assert(approx_eq(shui_step_brush_size(10.0, 1, 1.0, 500.0), 12.0, 1e-9));
    assert(approx_eq(shui_step_brush_size(10.0, -1, 1.0, 500.0), 9.0, 1e-9));
    assert(approx_eq(shui_step_brush_size(1.0, -1, 1.0, 500.0), 1.0, 1e-9));
    assert(approx_eq(shui_step_brush_size(490.0, 1, 1.0, 500.0), 500.0, 1e-9));

    for (i = 1; i <= 9; ++i) {
        assert(shui_key_to_opacity((char)('0' + i)) == i * 10);
    }
    assert(shui_key_to_opacity('0') == 100);
    assert(shui_key_to_opacity('x') == -1);

    /* Polyline vertex accumulation and close detection. */
    shui_gesture_init(&gs, SHUI_GESTURE_POLYLINE);
    assert(shui_poly_add(&gs, 10.0, 10.0) == 1);
    assert(shui_poly_add(&gs, 50.0, 10.0) == 1);
    assert(shui_poly_close(&gs) == 0); /* fewer than 3 verts */
    assert(shui_poly_add(&gs, 30.0, 40.0) == 1);
    assert(shui_poly_hit_close(&gs, 12.0, 11.0, 5.0) == 1);
    assert(shui_poly_hit_close(&gs, 40.0, 40.0, 5.0) == 0);
    assert(shui_poly_close(&gs) == 1);
    assert(shui_poly_add(&gs, 20.0, 20.0) == 0); /* already closed */
    shui_poly_reset(&gs);
    for (i = 0; i < (int)SHUI_POLY_MAX_VERTS; ++i) {
        assert(shui_poly_add(&gs, (double)i, (double)i) == 1);
    }
    assert(shui_poly_add(&gs, 99.0, 99.0) == 0); /* full */

    /* de Casteljau endpoint sanity. */
    shui_bezier_quad_eval(0.0, 0.0, 50.0, 100.0, 100.0, 0.0, 0.5, &bx, &by);
    assert(approx_eq(bx, 50.0, 1e-9) && approx_eq(by, 50.0, 1e-9));
    shui_bezier_cubic_eval(0.0, 0.0, 0.0, 100.0, 100.0, 100.0, 100.0, 0.0, 0.5, &bx, &by);
    assert(approx_eq(bx, 50.0, 1e-9) && approx_eq(by, 75.0, 1e-9));
}

static int rects_overlap(ShuiRect a, ShuiRect b)
{
    if (a.w <= 0 || a.h <= 0 || b.w <= 0 || b.h <= 0) return 0;
    if ((int)a.x + (int)a.w <= (int)b.x || (int)b.x + (int)b.w <= (int)a.x) return 0;
    if ((int)a.y + (int)a.h <= (int)b.y || (int)b.y + (int)b.h <= (int)a.y) return 0;
    return 1;
}

static int rect_inside(ShuiRect inner, ShuiRect outer)
{
    if (inner.w <= 0 || inner.h <= 0) return 1;
    return ((int)inner.x >= (int)outer.x &&
            (int)inner.y >= (int)outer.y &&
            (int)inner.x + (int)inner.w <= (int)outer.x + (int)outer.w &&
            (int)inner.y + (int)inner.h <= (int)outer.y + (int)outer.h);
}

static void test_dialog_layouts(void)
{
    static const int screens[][2] = {
        {640, 480}, {800, 600}, {1024, 768}, {1152, 870}
    };
    static const ShuiDialogLayout layouts[] = {
        SHUI_DLG_STACK, SHUI_DLG_SIDEBAR, SHUI_DLG_TABS, SHUI_DLG_STUDIO
    };
    size_t si, li;
    int req_h, has_prev;

    for (si = 0; si < sizeof(screens) / sizeof(screens[0]); ++si) {
        int sw = screens[si][0];
        int sh = screens[si][1];
        for (li = 0; li < sizeof(layouts) / sizeof(layouts[0]); ++li) {
            for (has_prev = 0; has_prev <= 1; ++has_prev) {
                for (req_h = 140; req_h <= 540; req_h += 100) {
                    ShuiDialogLayoutOpts opts;
                    ShuiDialogLayoutRects lr;
                    ShuiRect local_win;

                    memset(&opts, 0, sizeof(opts));
                    opts.screen_w = sw;
                    opts.screen_h = sh;
                    opts.req_w = 520;
                    opts.req_h = req_h;
                    opts.has_preview = has_prev;
                    opts.has_reset = 1;
                    opts.sidebar_w = 136;
                    opts.preview_w = 200;

                    shui_dialog_compute_layout(layouts[li], &opts, &lr);

                    assert(lr.window.w >= SHUI_DIALOG_MIN_W);
                    assert(lr.window.w <= SHUI_DIALOG_MAX_W);
                    assert(lr.window.h >= SHUI_DIALOG_MIN_H);
                    assert(lr.window.h <= SHUI_DIALOG_MAX_H);
                    assert(lr.window.x >= 0 && lr.window.y >= 42);
                    assert((int)lr.window.x + (int)lr.window.w <= sw);
                    assert((int)lr.window.y + (int)lr.window.h <= sh - 8);

                    local_win.x = 0;
                    local_win.y = 0;
                    local_win.w = lr.window.w;
                    local_win.h = lr.window.h;

                    assert(rect_inside(lr.sidebar, local_win));
                    assert(rect_inside(lr.tabs, local_win));
                    assert(rect_inside(lr.body, local_win));
                    assert(rect_inside(lr.preview, local_win));
                    assert(rect_inside(lr.footer, local_win));
                    assert(rect_inside(lr.ok_btn, lr.footer));
                    assert(rect_inside(lr.cancel_btn, lr.footer));
                    assert(rect_inside(lr.reset_btn, lr.footer));
                    assert(rect_inside(lr.preview_chk, lr.footer));

                    assert(!rects_overlap(lr.sidebar, lr.body));
                    assert(!rects_overlap(lr.sidebar, lr.preview));
                    assert(!rects_overlap(lr.sidebar, lr.footer));
                    assert(!rects_overlap(lr.tabs, lr.body));
                    assert(!rects_overlap(lr.tabs, lr.preview));
                    assert(!rects_overlap(lr.tabs, lr.footer));
                    assert(!rects_overlap(lr.body, lr.preview));
                    assert(!rects_overlap(lr.body, lr.footer));
                    assert(!rects_overlap(lr.preview, lr.footer));
                    assert(!rects_overlap(lr.ok_btn, lr.cancel_btn));
                    assert(!rects_overlap(lr.cancel_btn, lr.reset_btn));
                    assert(!rects_overlap(lr.reset_btn, lr.preview_chk));

                    if (layouts[li] == SHUI_DLG_SIDEBAR) {
                        assert(lr.sidebar.w > 0 && lr.sidebar.h > 0);
                    } else {
                        assert(lr.sidebar.w == 0);
                    }
                    if (layouts[li] == SHUI_DLG_TABS) {
                        assert(lr.tabs.w > 0 && lr.tabs.h > 0);
                    } else {
                        assert(lr.tabs.w == 0);
                    }
                    if (layouts[li] == SHUI_DLG_STUDIO || has_prev) {
                        assert(lr.preview.w > 0 && lr.preview.h > 0);
                        assert(lr.preview.w <= SHUI_LIVE_CANVAS_MAX_DIM);
                        assert(lr.preview.h <= SHUI_LIVE_CANVAS_MAX_DIM);
                    } else {
                        assert(lr.preview.w == 0);
                    }
                }
            }
        }
    }

    /* Minimum width stress test: footer buttons still never overlap. */
    {
        ShuiDialogLayoutOpts opts;
        ShuiDialogLayoutRects lr;
        memset(&opts, 0, sizeof(opts));
        opts.screen_w = 640;
        opts.screen_h = 480;
        opts.req_w = SHUI_DIALOG_MIN_W;
        opts.req_h = SHUI_DIALOG_MIN_H;
        opts.has_preview = 1;
        opts.has_reset = 1;
        shui_dialog_compute_layout(SHUI_DLG_SIDEBAR, &opts, &lr);
        assert(!rects_overlap(lr.ok_btn, lr.cancel_btn));
        assert(!rects_overlap(lr.cancel_btn, lr.reset_btn));
        assert(!rects_overlap(lr.reset_btn, lr.preview_chk));
        assert(!rects_overlap(lr.sidebar, lr.body));
        assert(!rects_overlap(lr.body, lr.preview));
    }
}

static void test_dialog_hsb_color_picker(void)
{
    static const uint8_t primaries[][3] = {
        {255, 0, 0}, {255, 255, 0}, {0, 255, 0},
        {0, 255, 255}, {0, 0, 255}, {255, 0, 255},
        {0, 0, 0}, {128, 128, 128}, {255, 255, 255}
    };
    static const int expect_hsb[][3] = {
        {0, 100, 100}, {60, 100, 100}, {120, 100, 100},
        {180, 100, 100}, {240, 100, 100}, {300, 100, 100},
        {0, 0, 0}, {0, 0, 50}, {0, 0, 100}
    };
    size_t i;
    int h, s, b;
    uint8_t rgb[3], rt[3];
    ShuiRect sv = {10, 20, 101, 101};
    ShuiRect hue = {120, 20, 20, 360};
    ShuiRect old_sw = {150, 20, 40, 30};
    ShuiRect new_sw = {195, 20, 40, 30};
    ShuiColorPicker2D cp;

    for (i = 0; i < sizeof(primaries) / sizeof(primaries[0]); ++i) {
        shui_rgb_to_hsb(primaries[i], &h, &s, &b);
        assert(h == expect_hsb[i][0]);
        assert(s == expect_hsb[i][1]);
        assert(b == expect_hsb[i][2]);
        shui_hsb_to_rgb(h, s, b, rt);
        assert(abs((int)rt[0] - (int)primaries[i][0]) <= 1);
        assert(abs((int)rt[1] - (int)primaries[i][1]) <= 1);
        assert(abs((int)rt[2] - (int)primaries[i][2]) <= 1);
    }

    /* Hue wrap boundaries (360 -> 0, -1 -> 359, 720 -> 0). */
    shui_hsb_to_rgb(360, 100, 100, rgb);
    assert(rgb[0] == 255 && rgb[1] == 0 && rgb[2] == 0);
    shui_hsb_to_rgb(720, 100, 100, rgb);
    assert(rgb[0] == 255 && rgb[1] == 0 && rgb[2] == 0);
    shui_hsb_to_rgb(-1, 100, 100, rgb);
    shui_hsb_to_rgb(359, 100, 100, rt);
    assert(rgb[0] == rt[0] && rgb[1] == rt[1] && rgb[2] == rt[2]);
    assert(rgb[0] == 255 && rgb[2] > 0);

    /* Dense grid round-trip stays within <= 3 LSB per channel. */
    for (h = 0; h < 360; h += 15) {
        for (s = 20; s <= 100; s += 20) {
            for (b = 20; b <= 100; b += 20) {
                int h2, s2, b2;
                shui_hsb_to_rgb(h, s, b, rgb);
                shui_rgb_to_hsb(rgb, &h2, &s2, &b2);
                assert(h2 >= 0 && h2 <= 359);
                assert(s2 >= 0 && s2 <= 100);
                assert(b2 >= 0 && b2 <= 100);
                shui_hsb_to_rgb(h2, s2, b2, rt);
                assert(abs((int)rt[0] - (int)rgb[0]) <= 3);
                assert(abs((int)rt[1] - (int)rgb[1]) <= 3);
                assert(abs((int)rt[2] - (int)rgb[2]) <= 3);
            }
        }
    }

    /* Hit-test & clamped drag mapping for SV and Hue bar. */
    assert(shui_cp2d_hit_sv(sv, 10, 20, &s, &b) == 1 && s == 0 && b == 100);
    assert(shui_cp2d_hit_sv(sv, 110, 120, &s, &b) == 1 && s == 100 && b == 0);
    assert(shui_cp2d_hit_sv(sv, 60, 70, &s, &b) == 1 && s == 50 && b == 50);
    assert(shui_cp2d_hit_sv(sv, -50, -50, &s, &b) == 0 && s == 0 && b == 100);
    assert(shui_cp2d_hit_sv(sv, 500, 500, &s, &b) == 0 && s == 100 && b == 0);

    assert(shui_cp2d_hit_hue(hue, 125, 20, &h) == 1 && h == 0);
    assert(shui_cp2d_hit_hue(hue, 125, 379, &h) == 1 && h == 359);
    assert(shui_cp2d_hit_hue(hue, 125, -10, &h) == 0 && h == 0);
    assert(shui_cp2d_hit_hue(hue, 125, 999, &h) == 0 && h == 359);

    rgb[0] = 64; rgb[1] = 128; rgb[2] = 192;
    shui_cp2d_init(&cp, sv, hue, old_sw, new_sw, rgb);
    shui_cp2d_set_hue(&cp, 0);
    shui_cp2d_set_sv(&cp, 100, 100);
    assert(cp.cur_rgb[0] == 255 && cp.cur_rgb[1] == 0 && cp.cur_rgb[2] == 0);
    shui_cp2d_revert(&cp);
    assert(cp.cur_rgb[0] == 64 && cp.cur_rgb[1] == 128 && cp.cur_rgb[2] == 192);
}

static void test_dialog_sections(void)
{
    ShuiDialogLayoutOpts opts;
    int i, is_cb = 0, idx;
    ShuiRect cb_r, row_r, tab_r;

    memset(&opts, 0, sizeof(opts));
    opts.screen_w = 800;
    opts.screen_h = 600;
    opts.req_w = 500;
    opts.req_h = 340;
    opts.has_preview = 1;

    /* Sidebar mode with checkboxes and cap of 16 sections. */
    shui_dialog_state_init(&g_dialog, SHUI_DLG_SIDEBAR, &opts);
    for (i = 0; i < (int)SHUI_DIALOG_MAX_SECTIONS; ++i) {
        char lbl[16];
        snprintf(lbl, sizeof(lbl), "Sec %d", i);
        assert(shui_dialog_add_section(&g_dialog, lbl, 1, (i % 2) == 0) == i);
    }
    assert(shui_dialog_add_section(&g_dialog, "Overflow", 0, 1) == -1);
    assert(g_dialog.section_count == (int)SHUI_DIALOG_MAX_SECTIONS);

    cb_r = shui_dialog_sidebar_checkbox_rect(&g_dialog, 1);
    idx = shui_dialog_sidebar_hit(&g_dialog, cb_r.x + 2, cb_r.y + 2, &is_cb);
    assert(idx == 1 && is_cb == 1);
    assert(shui_dialog_toggle_section_enabled(&g_dialog, 1) == 1);
    assert(g_dialog.sections[1].enabled == 1u);

    row_r = shui_dialog_sidebar_row_rect(&g_dialog, 2);
    idx = shui_dialog_sidebar_hit(&g_dialog, row_r.x + g_dialog.checkbox_col_w + 10, row_r.y + 4, &is_cb);
    assert(idx == 2 && is_cb == 0);
    assert(shui_dialog_set_active_section(&g_dialog, idx) == 1);
    assert(g_dialog.active_section == 2);
    assert(shui_dialog_set_active_section(&g_dialog, 99) == 0);

    /* Tabbed mode switching. */
    shui_dialog_state_init(&g_dialog, SHUI_DLG_TABS, &opts);
    assert(shui_dialog_add_section(&g_dialog, "One", 0, 1) == 0);
    assert(shui_dialog_add_section(&g_dialog, "Two", 0, 1) == 1);
    assert(shui_dialog_add_section(&g_dialog, "Three", 0, 1) == 2);
    tab_r = shui_dialog_tab_rect(&g_dialog, 2);
    assert(shui_dialog_tab_hit(&g_dialog, tab_r.x + 4, tab_r.y + 4) == 2);
    assert(shui_dialog_tab_hit(&g_dialog, 0, 0) == -1);
    assert(shui_dialog_toggle_section_enabled(&g_dialog, 0) == 0);
}

static int g_lc_calls;
static int g_lc_last_nx, g_lc_last_ny, g_lc_last_dx, g_lc_last_dy, g_lc_last_phase;
static void on_lc_ptr(void *user, int nx, int ny, int dx, int dy, int phase)
{
    (void)user;
    g_lc_calls++;
    g_lc_last_nx = nx;
    g_lc_last_ny = ny;
    g_lc_last_dx = dx;
    g_lc_last_dy = dy;
    g_lc_last_phase = phase;
}

static void test_dialog_widgets(void)
{
    ShuiRect grid = {10, 10, 90, 90};
    ShuiRect cbox = {0, 0, 200, 200};
    ShuiCurveSpline cs;
    uint32_t bins[SHUI_HIST_BINS];
    int heights[SHUI_HIST_BINS];
    ShuiLiveCanvas lc;
    ShuiRect big_r = {10, 10, 500, 400};
    int i, dx, dy, nx, ny, pdx, pdy;

    /* anchor_grid: all 9 cells hit-test and arrow vectors. */
    for (i = 0; i < 9; ++i) {
        ShuiRect cr = shui_anchor_grid_cell_rect(grid, i);
        assert(shui_anchor_grid_hit(grid, cr.x + cr.w / 2, cr.y + cr.h / 2) == i);
    }
    assert(shui_anchor_grid_hit(grid, 5, 5) == -1);
    assert(shui_anchor_grid_arrow_vec(4, 0, &dx, &dy) == 1 && dx == -1 && dy == -1);
    assert(shui_anchor_grid_arrow_vec(4, 4, &dx, &dy) == 0);
    assert(shui_anchor_grid_arrow_vec(0, 8, &dx, &dy) == 0); /* not adjacent */

    /* curve_spline: identity, monotone cubic S-curve, bounds, add/remove/cap. */
    shui_curve_init(&cs);
    assert(cs.count == 2);
    for (i = 0; i < 256; ++i) {
        assert(shui_curve_eval(&cs, i) == (uint8_t)i);
    }
    assert(shui_curve_add_point(&cs, 64, 40) == 1);
    assert(shui_curve_add_point(&cs, 192, 220) == 2);
    assert(shui_curve_eval(&cs, 0) == 0);
    assert(shui_curve_eval(&cs, 64) == 40);
    assert(shui_curve_eval(&cs, 192) == 220);
    assert(shui_curve_eval(&cs, 255) == 255);
    /* Monotone non-decreasing across entire 0..255 LUT. */
    for (i = 1; i < 256; ++i) {
        assert(cs.lut[i] >= cs.lut[i - 1]);
    }
    assert(shui_curve_hit_point(&cs, cbox, 0, 199, 6) == 0);
    assert(shui_curve_move_point(&cs, 1, 220, 50) == 1);
    assert(cs.pts[1].x == 191); /* clamped strictly before neighbor 192 */
    assert(shui_curve_remove_point(&cs, 0) == 0); /* protect left endpoint */
    assert(shui_curve_remove_point(&cs, 1) == 1);
    assert(cs.count == 3);
    /* Linear mode sanity. */
    cs.linear_mode = 1;
    shui_curve_rebuild_lut(&cs);
    assert(cs.lut[0] == 0 && cs.lut[255] == 255);
    /* Fill to cap 16 and verify 17th point rejected. */
    shui_curve_init(&cs);
    for (i = 1; i <= 14; ++i) {
        assert(shui_curve_add_point(&cs, i * 16, i * 16) >= 0);
    }
    assert(cs.count == (int)SHUI_CURVE_MAX_POINTS);
    assert(shui_curve_add_point(&cs, 13, 13) == -1);

    /* histogram: empty and peak normalization including large counts. */
    memset(bins, 0, sizeof(bins));
    assert(shui_histogram_normalize(bins, (int)SHUI_HIST_BINS, 60, heights) == 0);
    assert(heights[0] == 0 && heights[255] == 0);
    bins[10] = 50000000u;
    bins[20] = 100000000u;
    bins[30] = 25000000u;
    assert(shui_histogram_normalize(bins, (int)SHUI_HIST_BINS, 80, heights) == 1);
    assert(heights[10] == 40 && heights[20] == 80 && heights[30] == 20);
    assert(heights[0] == 0);

    /* Regression: exact boundary max_v = UINT32_MAX / max_bar_h must not wrap to 0. */
    {
        static const int bar_heights[] = {60, 80, 100, 240};
        size_t hi;
        for (hi = 0; hi < sizeof(bar_heights) / sizeof(bar_heights[0]); ++hi) {
            int max_bh = bar_heights[hi];
            uint32_t edge_max = 0xFFFFFFFFu / (uint32_t)max_bh;
            memset(bins, 0, sizeof(bins));
            bins[5] = edge_max;
            bins[6] = edge_max / 2u;
            assert(shui_histogram_normalize(bins, (int)SHUI_HIST_BINS, max_bh, heights) == 1);
            assert(heights[5] == max_bh);
            assert(heights[6] == max_bh / 2);

            bins[5] = 0xFFFFFFFFu;
            bins[6] = 0x80000000u;
            assert(shui_histogram_normalize(bins, (int)SHUI_HIST_BINS, max_bh, heights) == 1);
            assert(heights[5] == max_bh);
            assert(abs(heights[6] - max_bh / 2) <= 1);
        }
    }

    /* live_canvas: clamped <= 240x240, coord mapping & pointer drag callback. */
    shui_live_canvas_init(&lc, big_r, 1001, 501);
    assert(lc.view_rect.w == SHUI_LIVE_CANVAS_MAX_DIM);
    assert(lc.view_rect.h == SHUI_LIVE_CANVAS_MAX_DIM);
    lc.on_pointer = on_lc_ptr;
    g_lc_calls = 0;

    assert(shui_live_canvas_map_point(&lc, 10, 10, &nx, &ny, &pdx, &pdy) == 1);
    assert(nx == 0 && ny == 0 && pdx == 0 && pdy == 0);
    assert(shui_live_canvas_map_point(&lc, 249, 249, &nx, &ny, &pdx, &pdy) == 1);
    assert(nx == 1000 && ny == 1000 && pdx == 1000 && pdy == 500);

    assert(shui_live_canvas_pointer_event(&lc, 0, 0, SHUI_LC_PHASE_DOWN) == 0);
    assert(shui_live_canvas_pointer_event(&lc, 10, 10, SHUI_LC_PHASE_DOWN) == 1);
    assert(shui_live_canvas_pointer_event(&lc, 999, 999, SHUI_LC_PHASE_DRAG) == 1);
    assert(g_lc_last_nx == 1000 && g_lc_last_ny == 1000);
    assert(shui_live_canvas_pointer_event(&lc, 129, 129, SHUI_LC_PHASE_UP) == 1);
    assert(g_lc_calls == 3 && g_lc_last_phase == SHUI_LC_PHASE_UP);
    assert(lc.dragging == 0);
}

static void test_dialog_encode_params_json(void)
{
    ShuiParamBinding params[7];
    char buf[256];
    char tiny[12];
    int n;

    memset(params, 0, sizeof(params));
    params[0].key = "flag";
    params[0].kind = SHUI_PARAM_BOOL;
    params[0].i_val = 1;

    params[1].key = "count";
    params[1].kind = SHUI_PARAM_INT;
    params[1].i_val = -42;

    params[2].key = "gain";
    params[2].kind = SHUI_PARAM_FIXED;
    params[2].i_val = -125;
    params[2].fx_digits = 2;

    params[3].key = "tiny";
    params[3].kind = SHUI_PARAM_FIXED;
    params[3].i_val = -5;
    params[3].fx_digits = 2;

    params[4].key = "min32";
    params[4].kind = SHUI_PARAM_FIXED;
    params[4].i_val = (-2147483647 - 1);
    params[4].fx_digits = 3;

    params[5].key = "color";
    params[5].kind = SHUI_PARAM_COLOR_HEX;
    params[5].rgb[0] = 0x0A;
    params[5].rgb[1] = 0xB4;
    params[5].rgb[2] = 0xFF;

    params[6].key = "note";
    params[6].kind = SHUI_PARAM_STRING;
    params[6].s_val = "a\"b\\c\nd\x01";

    n = shui_dialog_encode_params_json(params, 7, buf, sizeof(buf));
    assert(n > 0 && (size_t)n == strlen(buf));
    assert(strcmp(
        buf,
        "{\"flag\":true,\"count\":-42,\"gain\":-1.25,\"tiny\":-0.05,"
        "\"min32\":-2147483.648,\"color\":\"#0AB4FF\","
        "\"note\":\"a\\\"b\\\\c\\nd\\u0001\"}") == 0);

    /* Overflow returns -1 and leaves NUL-terminated empty string. */
    assert(shui_dialog_encode_params_json(params, 7, tiny, sizeof(tiny)) == -1);
    assert(tiny[0] == '\0');

    /* Invalid key or fixed digits return -1. */
    {
        ShuiParamBinding bad;
        memset(&bad, 0, sizeof(bad));
        bad.key = "bad\x07";
        bad.kind = SHUI_PARAM_BOOL;
        assert(shui_dialog_encode_params_json(&bad, 1, buf, sizeof(buf)) == -1);

        bad.key = "fx";
        bad.kind = SHUI_PARAM_FIXED;
        bad.fx_digits = 5;
        assert(shui_dialog_encode_params_json(&bad, 1, buf, sizeof(buf)) == -1);
    }

    /* Empty binding list produces valid "{}". */
    assert(shui_dialog_encode_params_json(NULL, 0, buf, sizeof(buf)) == 2);
    assert(strcmp(buf, "{}") == 0);
}

static void test_bezier_path_editor(void)
{
    ShuiBezierPath bp;
    int i, which = -1;

    shui_bezier_init(&bp);
    assert(bp.count == 0 && bp.closed == 0u && bp.active_knot == -1);
    assert(shui_bezier_close(&bp) == 0);
    assert(shui_bezier_hit_knot(&bp, 0.0f, 0.0f, 5.0f) == -1);
    assert(shui_bezier_hit_handle(&bp, 0.0f, 0.0f, 5.0f, &which) == -1 && which == -1);

    /* Non-finite anchor rejected cleanly. */
    assert(shui_bezier_add_knot(&bp, (float)NAN, 10.0f, 1u) == -1);
    assert(shui_bezier_add_knot(&bp, 10.0f, (float)INFINITY, 0u) == -1);
    assert(shui_bezier_add_knot(&bp, (float)-INFINITY, 0.0f, 0u) == -1);
    assert(bp.count == 0);

    /* Add smooth knot 0 and corner knot 1. */
    assert(shui_bezier_add_knot(&bp, 100.0f, 100.0f, 1u) == 0);
    assert(bp.active_knot == 0);
    assert(shui_bezier_add_knot(&bp, 200.0f, 150.0f, 0u) == 1);
    assert(bp.active_knot == 1);

    /* Out-of-range and non-finite handle edits rejected. */
    assert(shui_bezier_set_handles(&bp, -1, 0.0f, 0.0f, 0.0f, 0.0f) == 0);
    assert(shui_bezier_set_handles(&bp, 2, 0.0f, 0.0f, 0.0f, 0.0f) == 0);
    assert(shui_bezier_set_handles(&bp, 0, (float)NAN, 100.0f, 120.0f, 100.0f) == 0);
    assert(shui_bezier_set_handles(&bp, 0, 80.0f, 100.0f, (float)INFINITY, 100.0f) == 0);

    /* Smooth knot symmetric handles (in sets mirrored out; out-only mirrors in). */
    assert(shui_bezier_set_handles(&bp, 0, 80.0f, 90.0f, 999.0f, 999.0f) == 1);
    assert(approx_eq(bp.knots[0].ix, 80.0, 1e-5) && approx_eq(bp.knots[0].iy, 90.0, 1e-5));
    assert(approx_eq(bp.knots[0].ox, 120.0, 1e-5) && approx_eq(bp.knots[0].oy, 110.0, 1e-5));

    assert(shui_bezier_set_handles(&bp, 0, 100.0f, 100.0f, 130.0f, 100.0f) == 1);
    assert(approx_eq(bp.knots[0].ix, 70.0, 1e-5) && approx_eq(bp.knots[0].iy, 100.0, 1e-5));
    assert(approx_eq(bp.knots[0].ox, 130.0, 1e-5) && approx_eq(bp.knots[0].oy, 100.0, 1e-5));

    /* Corner knot independent handles. */
    assert(shui_bezier_set_handles(&bp, 1, 180.0f, 140.0f, 230.0f, 180.0f) == 1);
    assert(approx_eq(bp.knots[1].ix, 180.0, 1e-5) && approx_eq(bp.knots[1].iy, 140.0, 1e-5));
    assert(approx_eq(bp.knots[1].ox, 230.0, 1e-5) && approx_eq(bp.knots[1].oy, 180.0, 1e-5));

    /* Hit-test knots and active-knot handles (0=in, 1=out). */
    assert(shui_bezier_hit_knot(&bp, 102.0f, 99.0f, 5.0f) == 0);
    assert(shui_bezier_hit_knot(&bp, 199.0f, 151.0f, 5.0f) == 1);
    assert(shui_bezier_hit_knot(&bp, 500.0f, 500.0f, 5.0f) == -1);
    assert(shui_bezier_hit_knot(&bp, (float)NAN, 100.0f, 5.0f) == -1);
    assert(shui_bezier_hit_knot(&bp, 100.0f, 100.0f, -1.0f) == -1);

    bp.active_knot = 0;
    assert(shui_bezier_hit_handle(&bp, 71.0f, 100.0f, 4.0f, &which) == 0 && which == 0);
    assert(shui_bezier_hit_handle(&bp, 129.0f, 101.0f, 4.0f, &which) == 0 && which == 1);
    assert(shui_bezier_hit_handle(&bp, 180.0f, 140.0f, 4.0f, &which) == -1 && which == -1);

    /* Move handle on smooth knot mirrors opposite handle. */
    assert(shui_bezier_move_handle(&bp, 0, 1, 140.0f, 120.0f) == 1);
    assert(approx_eq(bp.knots[0].ox, 140.0, 1e-5) && approx_eq(bp.knots[0].oy, 120.0, 1e-5));
    assert(approx_eq(bp.knots[0].ix, 60.0, 1e-5) && approx_eq(bp.knots[0].iy, 80.0, 1e-5));
    assert(shui_bezier_move_handle(&bp, 0, 2, 10.0f, 10.0f) == 0);
    assert(shui_bezier_move_handle(&bp, 0, 0, (float)INFINITY, 0.0f) == 0);

    /* Move handle on corner knot leaves opposite handle untouched. */
    assert(shui_bezier_move_handle(&bp, 1, 0, 160.0f, 100.0f) == 1);
    assert(approx_eq(bp.knots[1].ix, 160.0, 1e-5) && approx_eq(bp.knots[1].iy, 100.0, 1e-5));
    assert(approx_eq(bp.knots[1].ox, 230.0, 1e-5) && approx_eq(bp.knots[1].oy, 180.0, 1e-5));

    /* Move knot translates both handles with the anchor. */
    assert(shui_bezier_move_knot(&bp, 0, 110.0f, 115.0f) == 1);
    assert(approx_eq(bp.knots[0].ax, 110.0, 1e-5) && approx_eq(bp.knots[0].ay, 115.0, 1e-5));
    assert(approx_eq(bp.knots[0].ox, 150.0, 1e-5) && approx_eq(bp.knots[0].oy, 135.0, 1e-5));
    assert(approx_eq(bp.knots[0].ix, 70.0, 1e-5) && approx_eq(bp.knots[0].iy, 95.0, 1e-5));
    assert(shui_bezier_move_knot(&bp, 0, (float)NAN, 0.0f) == 0);
    assert(shui_bezier_move_knot(&bp, 9, 0.0f, 0.0f) == 0);

    /* Close blocks further adds; cap at SHUI_BEZIER_MAX_KNOTS (32). */
    assert(shui_bezier_close(&bp) == 1);
    assert(shui_bezier_close(&bp) == 0);
    assert(shui_bezier_add_knot(&bp, 50.0f, 50.0f, 0u) == -1);

    shui_bezier_clear(&bp);
    assert(bp.count == 0 && bp.closed == 0u && bp.active_knot == -1);
    for (i = 0; i < (int)SHUI_BEZIER_MAX_KNOTS; ++i) {
        assert(shui_bezier_add_knot(&bp, (float)i * 10.0f, 0.0f, 1u) == i);
    }
    assert(shui_bezier_add_knot(&bp, 999.0f, 0.0f, 1u) == -1);
    assert(bp.count == (int)SHUI_BEZIER_MAX_KNOTS);
}

static void test_action_list_widget(void)
{
    ShuiActionListState st;
    const char *batch[3] = {"Select All", "Fill", "Export\xE2\x80\xA6"};
    int i;
    ShuiRect r, lr;

    shui_action_list_init(&st);
    assert(st.recording == 0u && st.step_count == 0 && st.selected_idx == -1 && st.scroll_idx == 0);

    /* Add/cap at SHUI_ACTION_MAX_STEPS (64). */
    for (i = 0; i < (int)SHUI_ACTION_MAX_STEPS; ++i) {
        char buf[32];
        snprintf(buf, sizeof(buf), "Step %d", i);
        assert(shui_action_list_add_step(&st, buf) == i);
    }
    assert(st.step_count == (int)SHUI_ACTION_MAX_STEPS);
    assert(st.selected_idx == (int)SHUI_ACTION_MAX_STEPS - 1);
    assert(shui_action_list_add_step(&st, "Overflow") == -1);

    /* Set steps replaces list and converts UTF-8 ellipsis to MacRoman. */
    st.recording = 1u;
    assert(shui_action_list_set_steps(&st, batch, 3) == 3);
    assert(st.recording == 1u);
    assert(st.step_count == 3 && st.selected_idx == 2);
    assert(strcmp(st.labels[0], "Select All") == 0);
    assert((unsigned char)st.labels[2][6] == 0xC9u);
    assert(shui_action_list_set_steps(&st, NULL, 2) == -1);

    /* Button hit-test 0..4 plus miss. */
    for (i = 0; i < SHUI_ACT_BTN_COUNT; ++i) {
        r = shui_action_list_btn_rect(10, 20, 200, 140, i);
        assert(r.w > 0 && r.h > 0);
        assert(shui_action_list_hit_btn(10, 20, 200, 140, r.x + r.w / 2, r.y + r.h / 2) == i);
    }
    assert(shui_action_list_hit_btn(10, 20, 200, 140, 0, 0) == -1);
    assert(shui_action_list_hit_btn(10, 20, 200, 140, 100, 30) == -1);

    /* Row hit-test with scroll offset and out-of-bounds miss. */
    lr = shui_action_list_list_rect(10, 20, 200, 140);
    assert(shui_action_list_hit_row(&st, 10, 20, 200, 140, lr.x + 10, lr.y + 4) == 0);
    assert(shui_action_list_hit_row(&st, 10, 20, 200, 140, lr.x + 10, lr.y + 20) == 1);
    assert(shui_action_list_hit_row(&st, 10, 20, 200, 140, lr.x + 10, lr.y + 36) == 2);
    assert(shui_action_list_hit_row(&st, 10, 20, 200, 140, lr.x + 10, lr.y + 52) == -1);

    st.scroll_idx = 1;
    assert(shui_action_list_hit_row(&st, 10, 20, 200, 140, lr.x + 10, lr.y + 4) == 1);
    assert(shui_action_list_hit_row(&st, 10, 20, 200, 140, lr.x + 10, lr.y + 20) == 2);
    assert(shui_action_list_hit_row(&st, 10, 20, 200, 140, lr.x + 10, lr.y + 36) == -1);
    assert(shui_action_list_hit_row(&st, 10, 20, 200, 140, 0, 0) == -1);

    /* Clear resets state cleanly. */
    shui_action_list_clear(&st);
    assert(st.recording == 0u && st.step_count == 0 && st.selected_idx == -1 && st.scroll_idx == 0);
    assert(shui_action_list_hit_row(&st, 10, 20, 200, 140, lr.x + 10, lr.y + 4) == -1);
}

int main(void)
{
    test_utf8_to_macroman();
    test_ui_ops();
    test_bitmask();
    test_thumb_hdr();
    test_valid_fixtures_and_chrome();
    test_menu_auto_split();
    test_invalid_manifests();
    test_overlay_parse_valid_and_reject();
    test_overlay_gestures_and_shortcuts();
    test_dialog_layouts();
    test_dialog_hsb_color_picker();
    test_dialog_sections();
    test_dialog_widgets();
    test_dialog_encode_params_json();
    test_bezier_path_editor();
    test_action_list_widget();

    printf("test_sheephybridui_c: PASS\n");
    printf("sizeof(ShuiManifest)=%lu\n", (unsigned long)sizeof(ShuiManifest));
    printf("sizeof(ShuiOverlay)=%lu\n", (unsigned long)sizeof(ShuiOverlay));
    printf("sizeof(ShuiGestureState)=%lu\n", (unsigned long)sizeof(ShuiGestureState));
    printf("sizeof(ShuiMenu)=%lu\n", (unsigned long)sizeof(ShuiMenu));
    printf("sizeof(ShuiMenuItem)=%lu\n", (unsigned long)sizeof(ShuiMenuItem));
    printf("sizeof(ShuiWidget)=%lu\n", (unsigned long)sizeof(ShuiWidget));
    printf("sizeof(ShuiToolbarState)=%lu\n", (unsigned long)sizeof(ShuiToolbarState));
    printf("sizeof(ShuiDockContainerState)=%lu\n", (unsigned long)sizeof(ShuiDockContainerState));
    printf("sizeof(ShuiTreeState)=%lu\n", (unsigned long)sizeof(ShuiTreeState));
    printf("sizeof(ShuiDocTabStrip)=%lu\n", (unsigned long)sizeof(ShuiDocTabStrip));
    printf("sizeof(ShuiTaskBarContext)=%lu\n", (unsigned long)sizeof(ShuiTaskBarContext));
    printf("sizeof(ShuiDialogLayoutOpts)=%lu\n", (unsigned long)sizeof(ShuiDialogLayoutOpts));
    printf("sizeof(ShuiDialogLayoutRects)=%lu\n", (unsigned long)sizeof(ShuiDialogLayoutRects));
    printf("sizeof(ShuiDialogState)=%lu\n", (unsigned long)sizeof(ShuiDialogState));
    printf("sizeof(ShuiColorPicker2D)=%lu\n", (unsigned long)sizeof(ShuiColorPicker2D));
    printf("sizeof(ShuiCurveSpline)=%lu\n", (unsigned long)sizeof(ShuiCurveSpline));
    printf("sizeof(ShuiHistogramStops)=%lu\n", (unsigned long)sizeof(ShuiHistogramStops));
    printf("sizeof(ShuiLiveCanvas)=%lu\n", (unsigned long)sizeof(ShuiLiveCanvas));
    printf("sizeof(ShuiParamBinding)=%lu\n", (unsigned long)sizeof(ShuiParamBinding));
    printf("sizeof(ShuiBezierPath)=%lu\n", (unsigned long)sizeof(ShuiBezierPath));
    printf("sizeof(ShuiActionListState)=%lu\n", (unsigned long)sizeof(ShuiActionListState));
    return 0;
}
