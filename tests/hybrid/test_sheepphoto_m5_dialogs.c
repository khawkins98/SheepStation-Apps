#include "sp_canvassize.h"
#include "sp_colorbal.h"
#include "sp_dialog.h"
#include "sp_gallery.h"
#include "sp_huesat.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef SP_DEFAULT_SCHEMA_PATH
#define SP_DEFAULT_SCHEMA_PATH "build/photocraft/ref/schema.json"
#endif

static void test_dialog_heights(void)
{
    assert(SP_HUESAT_DLG_H <= SP_DIALOG_MAX_HEIGHT);
    assert(SP_COLORBAL_DLG_H <= SP_DIALOG_MAX_HEIGHT);
    assert(SP_CANVASSIZE_DLG_H <= SP_DIALOG_MAX_HEIGHT);
    assert(SP_GALLERY_DLG_H <= SP_DIALOG_MAX_HEIGHT);
    assert(SP_GALLERY_DLG_W == 520 && SP_GALLERY_DLG_H == 372);
    assert(SP_CTRL_SLIDER == 50);
    printf("  [PASS] test_dialog_heights (hs=%d cb=%d cs=%d gal=%dx%d <= %d)\n",
           SP_HUESAT_DLG_H, SP_COLORBAL_DLG_H, SP_CANVASSIZE_DLG_H,
           SP_GALLERY_DLG_W, SP_GALLERY_DLG_H, SP_DIALOG_MAX_HEIGHT);
}

static void test_huesat_model_ramp_and_json(void)
{
    SpHueSatModel m;
    uint8_t rgb[3], rgb2[3];
    char out[768];
    int i;

    sp_huesat_init(&m);
    assert(m.active_channel == 0 && m.colorize == 0 && m.preview_enabled == 1);
    for (i = 0; i < SP_HUESAT_CHANNEL_COUNT; ++i) {
        assert(sp_huesat_range_is_default(&m.ranges[i]));
    }

    /* HSL -> RGB primary sanity & bounds */
    sp_huesat_hsl_to_rgb(0.0f, 1.0f, 0.5f, rgb);
    assert(rgb[0] == 255 && rgb[1] == 0 && rgb[2] == 0);
    sp_huesat_hsl_to_rgb(120.0f, 1.0f, 0.5f, rgb);
    assert(rgb[0] == 0 && rgb[1] == 255 && rgb[2] == 0);
    sp_huesat_hsl_to_rgb(240.0f, 1.0f, 0.5f, rgb);
    assert(rgb[0] == 0 && rgb[1] == 0 && rgb[2] == 255);
    sp_huesat_hsl_to_rgb(60.0f, 1.0f, 0.5f, rgb);
    assert(rgb[0] == 255 && rgb[1] == 255 && rgb[2] == 0);
    sp_huesat_hsl_to_rgb(180.0f, 1.0f, 0.5f, rgb);
    assert(rgb[0] == 0 && rgb[1] == 255 && rgb[2] == 255);
    sp_huesat_hsl_to_rgb(300.0f, 1.0f, 0.5f, rgb);
    assert(rgb[0] == 255 && rgb[1] == 0 && rgb[2] == 255);
    sp_huesat_hsl_to_rgb(-120.0f, 1.0f, 0.5f, rgb); /* wraps to 240 (blue) */
    assert(rgb[0] == 0 && rgb[1] == 0 && rgb[2] == 255);
    sp_huesat_hsl_to_rgb(45.0f, 0.0f, 0.5f, rgb);
    assert(rgb[0] == rgb[1] && rgb[1] == rgb[2]);
    sp_huesat_hsl_to_rgb(0.0f, 2.0f, 1.5f, rgb);
    assert(rgb[0] == 255 && rgb[1] == 255 && rgb[2] == 255);
    sp_huesat_hsl_to_rgb(0.0f, 1.0f, -0.5f, rgb);
    assert(rgb[0] == 0 && rgb[1] == 0 && rgb[2] == 0);

    /* Ramp identity when default */
    for (i = 0; i < 256; ++i) {
        sp_huesat_eval_ramp_rgb(&m, 0, i, 256, rgb);
        sp_huesat_eval_ramp_rgb(&m, 1, i, 256, rgb2);
        assert(rgb[0] == rgb2[0] && rgb[1] == rgb2[1] && rgb[2] == rgb2[2]);
    }

    /* Master +120 deg hue shift rotates red (pos=0) to green. */
    m.ranges[0].hue = 120;
    sp_huesat_eval_ramp_rgb(&m, 1, 0, 256, rgb);
    assert(rgb[1] > 250 && rgb[0] < 5 && rgb[2] < 5);

    /* Per-range independence: editing Greens does not alter Master or Reds. */
    sp_huesat_init(&m);
    m.ranges[3].hue = -45;
    m.ranges[3].saturation = 60;
    m.ranges[3].lightness = -10;
    /* Red (pos=0) unaffected by Greens band. */
    sp_huesat_eval_ramp_rgb(&m, 0, 0, 256, rgb);
    sp_huesat_eval_ramp_rgb(&m, 1, 0, 256, rgb2);
    assert(rgb[0] == rgb2[0] && rgb[1] == rgb2[1] && rgb[2] == rgb2[2]);

    /* Clamping */
    m.ranges[0].hue = 999;
    m.ranges[0].saturation = -999;
    m.ranges[0].lightness = 250;
    sp_huesat_clamp_range(&m.ranges[0]);
    assert(m.ranges[0].hue == 180 && m.ranges[0].saturation == -100 && m.ranges[0].lightness == 100);

    /* JSON encoding omits default bands and emits modified bands verbatim. */
    sp_huesat_init(&m);
    m.ranges[0].hue = 30;
    m.ranges[0].saturation = -20;
    m.ranges[0].lightness = 15;
    m.ranges[1].hue = 12;
    m.ranges[5].lightness = -35;
    assert(sp_huesat_encode_exec_json(&m, out, sizeof(out)) > 0);
    assert(strcmp(out,
                  "{\"cmd\":\"image.adjustments.hueSaturation\",\"params\":"
                  "{\"hue\":30,\"saturation\":-20,\"lightness\":15,\"colorize\":false,"
                  "\"reds\":{\"hue\":12,\"saturation\":0,\"lightness\":0},"
                  "\"blues\":{\"hue\":0,\"saturation\":0,\"lightness\":-35}}}") == 0);

    /* Colorize mode clamps negative saturation and locks ramp hue. */
    sp_huesat_init(&m);
    m.active_channel = 4;
    m.ranges[0].hue = 60;
    m.ranges[0].saturation = -40;
    sp_huesat_set_colorize(&m, 1);
    assert(m.colorize == 1 && m.active_channel == 0 && m.ranges[0].saturation == 0);
    m.ranges[0].saturation = 80;
    sp_huesat_eval_ramp_rgb(&m, 1, 0, 256, rgb);
    sp_huesat_eval_ramp_rgb(&m, 1, 180, 256, rgb2);
    assert(rgb[0] == rgb2[0] && rgb[1] == rgb2[1] && rgb[2] == rgb2[2]);
    assert(sp_huesat_encode_preview_json(&m, out, sizeof(out)) > 0);
    assert(strstr(out, "\"cmd\":\"preview.set\"") != NULL);
    assert(strstr(out, "\"cmd\":\"image.adjustments.hueSaturation\"") != NULL);
    assert(strstr(out, "\"colorize\":true") != NULL);

    printf("  [PASS] test_huesat_model_ramp_and_json\n");
}

static void test_colorbal_ranges_and_json(void)
{
    SpColorBalModel m;
    char out[512];

    sp_colorbal_init(&m);
    assert(m.active_tone == SP_COLORBAL_MIDTONES);
    assert(m.preserve_luminosity == 1);
    assert(m.preview_enabled == 1);

    /* Independent 3-tuples preserved across tone switches. */
    m.tones[SP_COLORBAL_SHADOWS][0] = -15;
    m.tones[SP_COLORBAL_SHADOWS][1] = 20;
    m.tones[SP_COLORBAL_SHADOWS][2] = -50;
    m.tones[SP_COLORBAL_MIDTONES][0] = 35;
    m.tones[SP_COLORBAL_MIDTONES][1] = -10;
    m.tones[SP_COLORBAL_MIDTONES][2] = 5;
    m.tones[SP_COLORBAL_HIGHLIGHTS][0] = 150;  /* clamped to 100 */
    m.tones[SP_COLORBAL_HIGHLIGHTS][1] = -200; /* clamped to -100 */
    m.tones[SP_COLORBAL_HIGHLIGHTS][2] = 0;

    assert(sp_colorbal_encode_exec_json(&m, out, sizeof(out)) > 0);
    assert(strcmp(out,
                  "{\"cmd\":\"image.adjustments.colorBalance\",\"params\":"
                  "{\"shadows\":[-15,20,-50],\"midtones\":[35,-10,5],"
                  "\"highlights\":[100,-100,0],\"preserveLuminosity\":true}}") == 0);

    /* Reset single tone preserves other two. */
    sp_colorbal_reset_tone(&m, SP_COLORBAL_MIDTONES);
    m.preserve_luminosity = 0;
    assert(sp_colorbal_encode_params_json(&m, out, sizeof(out)) > 0);
    assert(strcmp(out,
                  "{\"shadows\":[-15,20,-50],\"midtones\":[0,0,0],"
                  "\"highlights\":[100,-100,0],\"preserveLuminosity\":false}") == 0);

    assert(sp_colorbal_encode_preview_json(&m, out, sizeof(out)) > 0);
    assert(strstr(out, "\"cmd\":\"preview.set\"") != NULL);
    assert(strstr(out, "\"cmd\":\"image.adjustments.colorBalance\"") != NULL);

    sp_colorbal_reset_all(&m);
    assert(m.preserve_luminosity == 1);
    assert(m.tones[0][0] == 0 && m.tones[1][0] == 0 && m.tones[2][0] == 0);

    printf("  [PASS] test_colorbal_ranges_and_json\n");
}

static void test_canvassize_anchor_clamp_and_json(void)
{
    static const char *const kExpectedKeys[9] = {
        "topLeft", "top", "topRight",
        "left", "center", "right",
        "bottomLeft", "bottom", "bottomRight"
    };
    SpCanvasSizeModel m;
    int r, c, dx, dy, ew, eh, parsed;
    char out[256];

    sp_canvassize_init(&m, 640, 480);
    assert(m.cur_w == 640 && m.cur_h == 480);
    assert(m.new_w == 640 && m.new_h == 480);
    assert(m.anchor == SP_ANCHOR_CENTER);
    assert(m.extension_color == SP_EXT_TRANSPARENT);

    /* 3x3 anchor hit-testing + key round-trip */
    for (r = 0; r < 3; ++r) {
        for (c = 0; c < 3; ++c) {
            int idx = r * 3 + c;
            int hit = sp_canvassize_hit_anchor(200, 70, 34,
                                               200 + c * 34 + 17, 70 + r * 34 + 17);
            assert(hit == idx);
            assert(strcmp(sp_canvassize_anchor_key(idx), kExpectedKeys[idx]) == 0);
            assert(sp_canvassize_anchor_from_key(kExpectedKeys[idx]) == idx);
        }
    }
    assert(sp_canvassize_hit_anchor(200, 70, 34, 199, 80) == -1);
    assert(sp_canvassize_hit_anchor(200, 70, 34, 200 + 102, 80) == -1);
    assert(sp_canvassize_hit_anchor(200, 70, 34, 210, 69) == -1);
    assert(sp_canvassize_hit_anchor(200, 70, 34, 210, 70 + 102) == -1);

    /* Anchor offsets match engine.rs exec_document_canvas_size verbatim. */
    sp_canvassize_anchor_offset(100, 80, 140, 100, SP_ANCHOR_TOP_LEFT, &dx, &dy);
    assert(dx == 0 && dy == 0);
    sp_canvassize_anchor_offset(100, 80, 140, 100, SP_ANCHOR_CENTER, &dx, &dy);
    assert(dx == 20 && dy == 10);
    sp_canvassize_anchor_offset(100, 80, 140, 100, SP_ANCHOR_BOTTOM_RIGHT, &dx, &dy);
    assert(dx == 40 && dy == 20);
    sp_canvassize_anchor_offset(100, 80, 60, 40, SP_ANCHOR_RIGHT, &dx, &dy);
    assert(dx == -40 && dy == -20);
    sp_canvassize_anchor_offset(100, 80, 60, 40, SP_ANCHOR_BOTTOM, &dx, &dy);
    assert(dx == -20 && dy == -40);

    /* Clamping 1..8192 & relative toggle */
    m.new_w = 0;
    m.new_h = 99999;
    sp_canvassize_effective_dims(&m, &ew, &eh);
    assert(ew == 1 && eh == 8192);

    sp_canvassize_init(&m, 640, 480);
    sp_canvassize_set_relative(&m, 1);
    assert(m.relative == 1 && m.new_w == 0 && m.new_h == 0);
    m.new_w = 160;
    m.new_h = -80;
    sp_canvassize_effective_dims(&m, &ew, &eh);
    assert(ew == 800 && eh == 400);
    m.anchor = SP_ANCHOR_BOTTOM_LEFT;
    assert(sp_canvassize_encode_exec_json(&m, out, sizeof(out)) > 0);
    assert(strcmp(out,
                  "{\"cmd\":\"document.canvasSize\",\"params\":"
                  "{\"w\":800,\"h\":400,\"anchor\":\"bottomLeft\"}}") == 0);
    /* Ensure no undocumented extensionColor key leaked. */
    assert(strstr(out, "extension") == NULL);

    /* Numeric parser */
    assert(sp_canvassize_parse_dim_str("1024", 0, &parsed) && parsed == 1024);
    assert(sp_canvassize_parse_dim_str(" -120 ", 1, &parsed) && parsed == -120);
    assert(!sp_canvassize_parse_dim_str("-120", 0, &parsed));
    assert(!sp_canvassize_parse_dim_str("12x", 1, &parsed));
    assert(!sp_canvassize_parse_dim_str("", 1, &parsed));

    printf("  [PASS] test_canvassize_anchor_clamp_and_json\n");
}

/* Minimal schema.json page builder (mimics engine/src/schema.rs OP_SCHEMA paging). */
static const char *skip_ws(const char *p, const char *end)
{
    while (p < end && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')) p++;
    return p;
}

static const char *skip_json_val(const char *p, const char *end)
{
    int depth = 0;
    p = skip_ws(p, end);
    if (p >= end) return end;
    if (*p == '"') {
        p++;
        while (p < end) {
            if (*p == '\\' && p + 1 < end) { p += 2; continue; }
            if (*p == '"') return p + 1;
            p++;
        }
        return end;
    }
    if (*p == '{' || *p == '[') {
        char open = *p, close = (open == '{') ? '}' : ']';
        depth = 1;
        p++;
        while (p < end && depth > 0) {
            if (*p == '"') {
                p = skip_json_val(p, end);
                continue;
            }
            if (*p == open) depth++;
            else if (*p == close) depth--;
            p++;
        }
        return p;
    }
    while (p < end && *p != ',' && *p != '}' && *p != ']') p++;
    return p;
}

static int load_real_schema_catalog(SpSchemaCatalog *cat, const char *path)
{
    FILE *fp = fopen(path, "rb");
    long fsz;
    char *buf;
    const char *p, *end, *arr_start;
    const char *cmd_starts[256];
    const char *cmd_ends[256];
    uint32_t total = 0, off = 0;
    char page[SP_SCHEMA_MAX_REPLY_BYTES];

    if (!fp) return 0;
    fseek(fp, 0, SEEK_END);
    fsz = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    buf = (char *)malloc((size_t)fsz + 1u);
    assert(buf != NULL);
    assert(fread(buf, 1, (size_t)fsz, fp) == (size_t)fsz);
    buf[fsz] = '\0';
    fclose(fp);

    end = buf + fsz;
    arr_start = strstr(buf, "\"commands\"");
    assert(arr_start != NULL);
    p = strchr(arr_start, '[');
    assert(p != NULL);
    p++;
    while (p < end) {
        const char *cs, *ce;
        p = skip_ws(p, end);
        if (*p == ']') break;
        if (*p == ',') { p++; continue; }
        cs = p;
        ce = skip_json_val(p, end);
        assert(total < 256u);
        cmd_starts[total] = cs;
        cmd_ends[total] = ce;
        total++;
        p = ce;
    }

    sp_schema_init(cat);
    while (off < total) {
        uint32_t take = SP_SCHEMA_PAGE_LIMIT;
        uint32_t i, next_off = 0;
        int has_more = 0;
        size_t pos = 0;
        if (off + take > total) take = total - off;
        pos += (size_t)snprintf(page + pos, sizeof(page) - pos,
                                "{\"total\":%u,\"offset\":%u,\"limit\":%u,",
                                (unsigned)total, (unsigned)off, (unsigned)take);
        if (off + take < total) {
            pos += (size_t)snprintf(page + pos, sizeof(page) - pos,
                                    "\"next_offset\":%u,\"commands\":[",
                                    (unsigned)(off + take));
        } else {
            pos += (size_t)snprintf(page + pos, sizeof(page) - pos,
                                    "\"next_offset\":null,\"commands\":[");
        }
        for (i = 0; i < take; ++i) {
            size_t clen = (size_t)(cmd_ends[off + i] - cmd_starts[off + i]);
            assert(pos + clen + 8u < sizeof(page));
            if (i > 0) page[pos++] = ',';
            memcpy(page + pos, cmd_starts[off + i], clen);
            pos += clen;
        }
        page[pos++] = ']';
        page[pos++] = '}';
        page[pos] = '\0';
        assert(sp_schema_parse_page(cat, page, pos, &next_off, &has_more) == 1);
        if (off + take < total) {
            assert(has_more == 1 && next_off == off + take);
        } else {
            assert(has_more == 0);
        }
        off += take;
    }

    free(buf);
    return (int)total;
}

static void test_gallery_real_schema_all_47(void)
{
    static const int kExpectedCounts[SP_GALLERY_CAT_COUNT] = {
        15, /* Artistic */
         8, /* Brush Strokes */
         3, /* Distort */
        14, /* Sketch */
         1, /* Stylize */
         6  /* Texture */
    };
    const char *schema_path = getenv("SP_SCHEMA_JSON");
    SpSchemaCatalog *cat = (SpSchemaCatalog *)calloc(1, sizeof(*cat));
    SpGalleryModel gm;
    char jbuf[2048];
    int total_cmds, c, r, seen_filters = 0;

    assert(cat != NULL);
    if (!schema_path || !schema_path[0]) schema_path = SP_DEFAULT_SCHEMA_PATH;
    total_cmds = load_real_schema_catalog(cat, schema_path);
    if (total_cmds == 0) {
        free(cat);
        printf("  [SKIP] test_gallery_real_schema_all_47 (no schema.json at %s; set SP_SCHEMA_JSON)\n",
               schema_path);
        return;
    }
    assert(total_cmds >= 176 && (uint32_t)total_cmds <= SP_SCHEMA_MAX_CMDS);
    assert(cat->cmd_count == (uint32_t)total_cmds);
    assert(cat->complete == 1);

    assert(sp_gallery_category_count() == 6);
    assert(sp_gallery_total_filters(cat) == 47);

    for (c = 0; c < SP_GALLERY_CAT_COUNT; ++c) {
        int cnt = sp_gallery_category_filter_count(cat, c);
        assert(cnt == kExpectedCounts[c]);
    }

    /* Initialize to a specific deep filter and verify selection. */
    assert(sp_gallery_init(&gm, cat, "filter.gallery.conteCrayon") == 1);
    assert(strcmp(sp_gallery_category_name(gm.active_category), "Sketch") == 0);
    assert(strcmp(gm.dlg.cmd->id, "filter.gallery.conteCrayon") == 0);
    assert(gm.dlg.param_count == 7u);
    assert(sp_gallery_encode_exec_json(&gm, jbuf, sizeof(jbuf)) > 0);
    assert(strstr(jbuf, "\"cmd\":\"filter.gallery.conteCrayon\"") != NULL);
    assert(strstr(jbuf, "\"foregroundLevel\":") != NULL);
    assert(strstr(jbuf, "\"texture\":\"canvas\"") != NULL);

    /* Exhaustively enumerate all 47 gallery filters across all 6 categories. */
    for (c = 0; c < SP_GALLERY_CAT_COUNT; ++c) {
        assert(sp_gallery_select_category(&gm, c) == 1);
        assert(sp_gallery_list_count(&gm) == kExpectedCounts[c]);
        for (r = 0; r < sp_gallery_list_count(&gm); ++r) {
            uint32_t pi;
            assert(sp_gallery_select_filter(&gm, r) == 1);
            assert(gm.dlg.cmd != NULL);
            assert(strncmp(gm.dlg.cmd->id, "filter.gallery.", 15) == 0);
            assert(gm.dlg.param_count <= 7u);
            for (pi = 0; pi < gm.dlg.param_count; ++pi) {
                const SpSchemaParam *p =
                    &cat->params[gm.dlg.cmd->param_start + gm.dlg.param_indices[pi]];
                if (p->type == SP_PT_CHOICE) {
                    assert(p->choice_count <= 31u);
                }
            }
            assert(sp_gallery_encode_exec_json(&gm, jbuf, sizeof(jbuf)) > 0);
            assert(strstr(jbuf, gm.dlg.cmd->id) != NULL);
            assert(sp_gallery_encode_preview_json(&gm, jbuf, sizeof(jbuf)) > 0);
            assert(strstr(jbuf, "\"cmd\":\"preview.set\"") != NULL);
            seen_filters++;
        }
    }
    assert(seen_filters == 47);

    /* List-row hit testing with scrolling. */
    assert(sp_gallery_hit_list_row(20, 66, 12, 178, 66, 316, 20, 0, 15) == 0);
    assert(sp_gallery_hit_list_row(20, 106, 12, 178, 66, 316, 20, 3, 15) == 5);
    assert(sp_gallery_hit_list_row(20, 106, 12, 178, 66, 316, 20, 14, 15) == -1);
    assert(sp_gallery_hit_list_row(5, 80, 12, 178, 66, 316, 20, 0, 15) == -1);

    /* Reset restores defaults. */
    assert(sp_gallery_select_category(&gm, 0) == 1);
    if (gm.dlg.param_count > 0) {
        float orig = gm.dlg.values[0].num_val;
        gm.dlg.values[0].num_val = orig + 5.0f;
        sp_gallery_reset_current(&gm);
        assert(gm.dlg.values[0].num_val == orig);
    }

    free(cat);
    printf("  [PASS] test_gallery_real_schema_all_47 (%d cmds, 6 cats, 47 gallery filters)\n",
           total_cmds);
}

int main(void)
{
    printf("Running SheepPhoto M5 custom classic dialogs host tests...\n");
    test_dialog_heights();
    test_huesat_model_ramp_and_json();
    test_colorbal_ranges_and_json();
    test_canvassize_anchor_clamp_and_json();
    test_gallery_real_schema_all_47();
    printf("ALL M5 DIALOG HOST TESTS PASSED.\n");
    return 0;
}
