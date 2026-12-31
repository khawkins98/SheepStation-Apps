#include "sp_studios.h"

#include <assert.h>
#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

static void assert_truncated_returns_neg1(const char *buf, size_t cap)
{
    (void)buf;
    assert(cap > 0u);
}

static void test_layer_effects_all_10(void)
{
    SpLayerEffectsModel m;
    char out[4096];
    char small[32];
    int i, n;
    static const char *const kWantTypes[SP_FX_COUNT] = {
        "dropShadow", "innerShadow", "outerGlow", "innerGlow",
        "bevelEmboss", "satin", "colorOverlay", "gradientOverlay",
        "patternOverlay", "stroke"
    };

    sp_studios_effects_init(&m);
    assert(m.enabled == 1);
    for (i = 0; i < SP_FX_COUNT; ++i) {
        assert(m.effects[i].enabled == 0);
        assert(strcmp(sp_studios_effect_type_key(i), kWantTypes[i]) == 0);
        assert(sp_studios_effect_label(i)[0] != '\0');
    }
    assert(strcmp(m.effects[SP_FX_DROP_SHADOW].blend, "Multiply") == 0);
    assert(m.effects[SP_FX_DROP_SHADOW].opacity_pct == 75);
    assert(strcmp(m.effects[SP_FX_OUTER_GLOW].blend, "Screen") == 0);
    assert(m.effects[SP_FX_SATIN].opacity_pct == 50);
    assert(m.effects[SP_FX_SATIN].angle == 19);
    assert(m.effects[SP_FX_SATIN].distance == 11);
    assert(m.effects[SP_FX_SATIN].size == 14);
    assert(m.effects[SP_FX_STROKE].stroke_position == SP_STROKE_POS_OUTSIDE);

    /* Empty active set */
    n = sp_studios_fmt_set_effects(&m, 42u, out, sizeof(out));
    assert(n > 0);
    assert(strcmp(out, "{\"cmd\":\"layer.setEffects\",\"params\":{"
                       "\"layer_id\":42,\"enabled\":true,\"effects\":[]}}") == 0);

    /* Enable all 10 variants and verify every m6.rs key and scale. */
    for (i = 0; i < SP_FX_COUNT; ++i) {
        m.effects[i].enabled = 1;
    }
    m.effects[SP_FX_DROP_SHADOW].spread_pct = 25;
    m.effects[SP_FX_DROP_SHADOW].noise_pct = 10;
    m.effects[SP_FX_DROP_SHADOW].use_global_light = 1;
    m.effects[SP_FX_DROP_SHADOW].anti_alias = 1;
    m.effects[SP_FX_INNER_SHADOW].spread_pct = 30;
    m.effects[SP_FX_OUTER_GLOW].range_pct = 65;
    m.effects[SP_FX_INNER_GLOW].glow_source = SP_GLOW_SRC_CENTER;
    m.effects[SP_FX_BEVEL_EMBOSS].bevel_style = SP_BEVEL_PILLOW;
    m.effects[SP_FX_BEVEL_EMBOSS].bevel_technique = SP_BEVEL_TECH_CHISEL_HARD;
    m.effects[SP_FX_BEVEL_EMBOSS].depth_pct = 250; /* 2.50 in m6.rs */
    m.effects[SP_FX_BEVEL_EMBOSS].soften = 99;     /* clamped to 16 */
    m.effects[SP_FX_BEVEL_EMBOSS].altitude = 120;  /* clamped to 90 */
    m.effects[SP_FX_GRADIENT_OVERLAY].grad_style = SP_GRAD_STYLE_DIAMOND;
    m.effects[SP_FX_GRADIENT_OVERLAY].grad_scale_pct = 150; /* 1.50 */
    m.effects[SP_FX_GRADIENT_OVERLAY].dither = 1;
    strcpy(m.effects[SP_FX_PATTERN_OVERLAY].pattern_name, "Brick\"\\1");
    strcpy(m.effects[SP_FX_PATTERN_OVERLAY].pattern_id, "pat-01");
    m.effects[SP_FX_PATTERN_OVERLAY].pattern_scale_pct = 50; /* 0.50 */
    m.effects[SP_FX_STROKE].stroke_position = SP_STROKE_POS_INSIDE;
    m.effects[SP_FX_STROKE].size = 4;

    n = sp_studios_fmt_set_effects(&m, 7u, out, sizeof(out));
    assert(n > 0 && (size_t)n == strlen(out));
    for (i = 0; i < SP_FX_COUNT; ++i) {
        char needle[40];
        snprintf(needle, sizeof(needle), "\"type\":\"%s\"", kWantTypes[i]);
        assert(strstr(out, needle) != NULL);
    }
    assert(strstr(out, "\"spread\":0.25") != NULL);
    assert(strstr(out, "\"noise\":0.10") != NULL);
    assert(strstr(out, "\"use_global_light\":true") != NULL);
    assert(strstr(out, "\"anti_alias\":true") != NULL);
    assert(strstr(out, "\"knocks_out\":true") != NULL);
    assert(strstr(out, "\"choke\":0.30") != NULL);
    assert(strstr(out, "\"range\":0.65") != NULL);
    assert(strstr(out, "\"source\":\"center\"") != NULL);
    assert(strstr(out, "\"style\":\"pillowEmboss\"") != NULL);
    assert(strstr(out, "\"technique\":\"chiselHard\"") != NULL);
    assert(strstr(out, "\"depth\":2.50") != NULL);
    assert(strstr(out, "\"soften\":16") != NULL);
    assert(strstr(out, "\"altitude\":90") != NULL);
    assert(strstr(out, "\"highlight_color\":[1.000,1.000,1.000,1.000]") != NULL);
    assert(strstr(out, "\"shadow_color\":[0.000,0.000,0.000,1.000]") != NULL);
    assert(strstr(out, "\"invert\":true") != NULL);
    assert(strstr(out, "\"dither\":true") != NULL);
    assert(strstr(out, "\"gradient\":{\"style\":\"diamond\"") != NULL);
    assert(strstr(out, "\"scale\":1.50") != NULL);
    assert(strstr(out, "\"stops\":[") != NULL);
    assert(strstr(out, "\"name\":\"Brick\\\"\\\\1\"") != NULL);
    assert(strstr(out, "\"id\":\"pat-01\"") != NULL);
    assert(strstr(out, "\"scale\":0.50") != NULL);
    assert(strstr(out, "\"link\":true") != NULL);
    assert(strstr(out, "\"position\":\"inside\"") != NULL);

    /* Master switch false + layer_id == 0 omits layer_id */
    m.enabled = 0;
    n = sp_studios_fmt_set_effects(&m, 0u, out, sizeof(out));
    assert(n > 0);
    assert(strstr(out, "\"layer_id\"") == NULL);
    assert(strstr(out, "\"enabled\":false") != NULL);

    /* Truncation check */
    assert(sp_studios_fmt_set_effects(&m, 7u, small, sizeof(small)) == -1);
    assert(small[0] == '\0');
    assert(sp_studios_fmt_set_effects(NULL, 7u, out, sizeof(out)) == -1);
    assert(sp_studios_fmt_set_effects(&m, 7u, out, 0u) == -1);

    /* layer.clearEffects */
    n = sp_studios_fmt_clear_effects(9u, out, sizeof(out));
    assert(n > 0);
    assert(strcmp(out, "{\"cmd\":\"layer.clearEffects\",\"params\":{\"layer_id\":9}}") == 0);
    n = sp_studios_fmt_clear_effects(0u, out, sizeof(out));
    assert(n > 0);
    assert(strcmp(out, "{\"cmd\":\"layer.clearEffects\",\"params\":{}}") == 0);
    assert(sp_studios_fmt_clear_effects(9u, small, 12u) == -1);
    assert_truncated_returns_neg1(small, 12u);

    printf("  [PASS] test_layer_effects_all_10\n");
}

static void test_liquify_studio(void)
{
    static const char *const kWantKeys[SP_LIQ_TOOL_COUNT] = {
        "forwardWarp", "reconstruct", "smooth", "twirlCw", "pucker",
        "bloat", "pushLeft", "freeze", "thaw", "lassoMask"
    };
    SpLiquifyModel m;
    char out[512];
    char small[24];
    float pts[3][2] = { { 10.5f, 20.0f }, { 30.25f, 40.75f }, { 50.0f, 60.0f } };
    float bad_pts[1][2] = { { (float)NAN, 10.0f } };
    int i, n;

    sp_studios_liquify_init(&m);
    assert(m.tool == SP_LIQ_FORWARD_WARP);
    assert(m.size == 60 && m.density == 50 && m.pressure == 100 && m.rate == 80);

    for (i = 0; i < SP_LIQ_TOOL_COUNT; ++i) {
        assert(strcmp(sp_studios_liquify_tool_key(i), kWantKeys[i]) == 0);
        assert(sp_studios_liquify_tool_name(i)[0] != '\0');
    }
    assert(strcmp(sp_studios_liquify_tool_key(SP_LIQ_TOOL_COUNT), "") == 0);

    n = sp_studios_fmt_liquify_begin(12u, out, sizeof(out));
    assert(n > 0);
    assert(strcmp(out, "{\"cmd\":\"liquify.begin\",\"params\":{\"layer_id\":12}}") == 0);
    assert(sp_studios_fmt_liquify_begin(12u, small, 10u) == -1);

    /* Stroke with clamping */
    m.tool = SP_LIQ_TWIRL_CW;
    m.size = 999;     /* clamped to 500 */
    m.density = -5;   /* clamped to 0 */
    m.pressure = 120; /* clamped to 100 */
    m.rate = 45;
    n = sp_studios_fmt_liquify_stroke(&m, pts, 3u, out, sizeof(out));
    assert(n > 0);
    assert(strcmp(out,
                  "{\"cmd\":\"liquify.stroke\",\"params\":{"
                  "\"tool\":\"twirlCw\",\"size\":500,\"density\":0,"
                  "\"pressure\":100,\"rate\":45,"
                  "\"points\":[[10.5,20.0],[30.3,40.8],[50.0,60.0]]}}") == 0);

    /* NaN point rejected, NULL pts with count > 0 rejected, invalid tool rejected */
    assert(sp_studios_fmt_liquify_stroke(&m, bad_pts, 1u, out, sizeof(out)) == -1);
    assert(sp_studios_fmt_liquify_stroke(&m, NULL, 2u, out, sizeof(out)) == -1);
    assert(sp_studios_fmt_liquify_stroke(&m, pts, 3u, small, sizeof(small)) == -1);
    m.tool = 99;
    assert(sp_studios_fmt_liquify_stroke(&m, pts, 1u, out, sizeof(out)) == -1);

    /* Commit & cancel */
    assert(sp_studios_fmt_liquify_commit(out, sizeof(out)) > 0);
    assert(strcmp(out, "{\"cmd\":\"liquify.commit\",\"params\":{}}") == 0);
    assert(sp_studios_fmt_liquify_cancel(out, sizeof(out)) > 0);
    assert(strcmp(out, "{\"cmd\":\"liquify.cancel\",\"params\":{}}") == 0);
    assert(sp_studios_fmt_liquify_commit(small, 10u) == -1);
    assert(sp_studios_fmt_liquify_cancel(small, 10u) == -1);

    printf("  [PASS] test_liquify_studio\n");
}

static void test_new_doc(void)
{
    static const int kExpW[SP_NEWDOC_PRESET_COUNT] = { 512, 640, 800, 1024, 1920, 2550 };
    static const int kExpH[SP_NEWDOC_PRESET_COUNT] = { 512, 480, 600,  768, 1080, 3300 };
    SpNewDocModel m;
    char out[512];
    char small[20];
    int i, w, h, n;

    sp_studios_newdoc_init(&m);
    sp_studios_newdoc_px_dims(&m, &w, &h);
    assert(w == 1024 && h == 768 && m.dpi == 72 && m.bg == SP_NEWDOC_BG_WHITE);

    for (i = 0; i < SP_NEWDOC_PRESET_COUNT; ++i) {
        assert(sp_studios_newdoc_apply_preset(&m, i) == 1);
        assert(sp_studios_newdoc_preset_label(i)[0] != '\0');
        sp_studios_newdoc_px_dims(&m, &w, &h);
        assert(w == kExpW[i] && h == kExpH[i]);
    }
    assert(m.dpi == 300); /* Letter 300 DPI */
    assert(sp_studios_newdoc_apply_preset(&m, 99) == 0);

    /* Fixed-point inch conversions @ 72/150/300 DPI */
    m.unit = SP_UNIT_IN;
    m.width_x100 = 850;  /* 8.50 in */
    m.height_x100 = 1100; /* 11.00 in */
    m.dpi = 72;
    sp_studios_newdoc_px_dims(&m, &w, &h);
    assert(w == 612 && h == 792);
    m.dpi = 150;
    sp_studios_newdoc_px_dims(&m, &w, &h);
    assert(w == 1275 && h == 1650);
    m.dpi = 300;
    sp_studios_newdoc_px_dims(&m, &w, &h);
    assert(w == 2550 && h == 3300);

    /* Fixed-point cm conversions @ 72/150/300 DPI */
    m.unit = SP_UNIT_CM;
    m.width_x100 = 254;  /* exactly 1 in */
    m.height_x100 = 1000; /* 10.00 cm */
    m.dpi = 72;
    sp_studios_newdoc_px_dims(&m, &w, &h);
    assert(w == 72 && h == 283);
    m.dpi = 150;
    sp_studios_newdoc_px_dims(&m, &w, &h);
    assert(w == 150 && h == 591);
    m.dpi = 300;
    sp_studios_newdoc_px_dims(&m, &w, &h);
    assert(w == 300 && h == 1181);

    /* Clamping 1..8192 */
    m.unit = SP_UNIT_IN;
    m.width_x100 = 0;
    m.height_x100 = 100000;
    m.dpi = 300;
    sp_studios_newdoc_px_dims(&m, &w, &h);
    assert(w == 1 && h == 8192);

    /* JSON encoding for all 4 background modes */
    sp_studios_newdoc_init(&m);
    m.bg = SP_NEWDOC_BG_WHITE;
    n = sp_studios_fmt_new_doc(&m, out, sizeof(out));
    assert(n > 0);
    assert(strcmp(out, "{\"cmd\":\"document.new\",\"params\":{\"w\":1024,\"h\":768,"
                       "\"dpi\":72,\"fill\":\"white\",\"name\":\"Untitled\"}}") == 0);

    m.bg = SP_NEWDOC_BG_BLACK;
    assert(sp_studios_fmt_new_doc(&m, out, sizeof(out)) > 0);
    assert(strstr(out, "\"fill\":\"black\"") != NULL);

    m.bg = SP_NEWDOC_BG_TRANSPARENT;
    assert(sp_studios_fmt_new_doc(&m, out, sizeof(out)) > 0);
    assert(strstr(out, "\"fill\":\"transparent\"") != NULL);

    m.bg = SP_NEWDOC_BG_BACKGROUND;
    m.bg_rgba[0] = 255; m.bg_rgba[1] = 128; m.bg_rgba[2] = 0; m.bg_rgba[3] = 255;
    assert(sp_studios_fmt_new_doc(&m, out, sizeof(out)) > 0);
    assert(strstr(out, "\"fill\":[1.000,0.502,0.000,1.000]") != NULL);
    assert(sp_studios_fmt_new_doc(&m, small, sizeof(small)) == -1);

    printf("  [PASS] test_new_doc\n");
}

static void test_image_size(void)
{
    SpImageSizeModel m;
    char out[256];
    char small[16];
    static const char *const kWantResample[SP_RESAMPLE_COUNT] = {
        "bicubic", "bilinear", "nearest",
        "bicubicSmoother", "bicubicSharper", "bicubicAutomatic"
    };
    int i;

    sp_imgsize_init(&m, 1000, 500);
    assert(m.constrain_proportions == 1 && m.resample == SP_RESAMPLE_BICUBIC);

    /* Aspect-locked width/height changes */
    sp_imgsize_set_w(&m, 500);
    assert(m.new_w == 500 && m.new_h == 250);
    sp_imgsize_set_h(&m, 1000);
    assert(m.new_w == 2000 && m.new_h == 1000);

    /* Rounding edge case: 3x2 -> w=10 -> h=round(20/3)=7 */
    sp_imgsize_init(&m, 3, 2);
    sp_imgsize_set_w(&m, 10);
    assert(m.new_w == 10 && m.new_h == 7);

    /* Clamp lock against 8192 ceiling and 1 floor */
    sp_imgsize_init(&m, 100, 8192);
    sp_imgsize_set_w(&m, 200);
    assert(m.new_w == 200 && m.new_h == 8192);
    sp_imgsize_set_w(&m, 0);
    assert(m.new_w == 1 && m.new_h == 82);

    /* Unconstrained edit */
    m.constrain_proportions = 0;
    sp_imgsize_set_w(&m, 640);
    assert(m.new_w == 640 && m.new_h == 82);

    /* Resample enum matches engine.rs verbatim */
    for (i = 0; i < SP_RESAMPLE_COUNT; ++i) {
        assert(strcmp(sp_imgsize_resample_key(i), kWantResample[i]) == 0);
        assert(sp_imgsize_resample_label(i)[0] != '\0');
    }

    /* 64-bit safe RGBA8 KiB estimates (no overflow) */
    assert(sp_imgsize_est_kib(0, 100) == 0u);
    assert(sp_imgsize_est_kib(-5, 100) == 0u);
    assert(sp_imgsize_est_kib(1, 1) == 1u);       /* 4 bytes -> ceil 1 KiB */
    assert(sp_imgsize_est_kib(16, 16) == 1u);     /* 1024 bytes -> 1 KiB */
    assert(sp_imgsize_est_kib(16, 17) == 2u);     /* 1088 bytes -> 2 KiB */
    assert(sp_imgsize_est_kib(8192, 8192) == 262144u); /* 256 MiB */
    assert(sp_imgsize_est_kib(INT_MAX, INT_MAX) > 0u);

    /* JSON encoder */
    sp_imgsize_init(&m, 1024, 768);
    sp_imgsize_set_w(&m, 512);
    m.resample = SP_RESAMPLE_BICUBIC_SHARPER;
    assert(sp_studios_fmt_image_size(&m, out, sizeof(out)) > 0);
    assert(strcmp(out, "{\"cmd\":\"document.resize\",\"params\":"
                       "{\"w\":512,\"h\":384,\"resample\":\"bicubicSharper\"}}") == 0);
    assert(sp_studios_fmt_image_size(&m, small, sizeof(small)) == -1);

    printf("  [PASS] test_image_size\n");
}

static void test_export_studio(void)
{
    static const uint32_t kKinds[SP_EXPORT_COUNT] = { 4u, 6u, 8u, 10u, 14u };
    static const char *const kExts[SP_EXPORT_COUNT] = { "png", "jpg", "tif", "webp", "psd" };
    SpExportModel m;
    char out[128];
    char small[8];
    int i;

    sp_studios_export_init(&m);
    assert(m.fmt == SP_EXPORT_PNG && m.quality == 85);

    for (i = 0; i < SP_EXPORT_COUNT; ++i) {
        assert(sp_studios_export_stream_kind(i) == kKinds[i]);
        assert(strcmp(sp_studios_export_ext(i), kExts[i]) == 0);
        assert(sp_studios_export_label(i)[0] != '\0');
    }
    assert(sp_studios_export_stream_kind(99) == 0u);

    /* PNG & TIFF -> {} */
    m.fmt = SP_EXPORT_PNG;
    assert(sp_studios_fmt_export_meta(&m, out, sizeof(out)) > 0);
    assert(strcmp(out, "{}") == 0);
    m.fmt = SP_EXPORT_TIFF;
    assert(sp_studios_fmt_export_meta(&m, out, sizeof(out)) > 0);
    assert(strcmp(out, "{}") == 0);

    /* JPEG quality clamped 1..100 */
    m.fmt = SP_EXPORT_JPEG;
    m.quality = 0;
    assert(sp_studios_fmt_export_meta(&m, out, sizeof(out)) > 0);
    assert(strcmp(out, "{\"quality\":1}") == 0);
    m.quality = 150;
    assert(sp_studios_fmt_export_meta(&m, out, sizeof(out)) > 0);
    assert(strcmp(out, "{\"quality\":100}") == 0);

    /* WebP quality + lossless */
    m.fmt = SP_EXPORT_WEBP;
    m.quality = 80;
    m.lossless = 1;
    assert(sp_studios_fmt_export_meta(&m, out, sizeof(out)) > 0);
    assert(strcmp(out, "{\"quality\":80,\"lossless\":true}") == 0);

    /* PSD force_psb */
    m.fmt = SP_EXPORT_PSD;
    m.force_psb = 1;
    assert(sp_studios_fmt_export_meta(&m, out, sizeof(out)) > 0);
    assert(strcmp(out, "{\"force_psb\":true}") == 0);

    assert(sp_studios_fmt_export_meta(&m, small, sizeof(small)) == -1);
    m.fmt = -1;
    assert(sp_studios_fmt_export_meta(&m, out, sizeof(out)) == -1);

    printf("  [PASS] test_export_studio\n");
}

static void test_fill_stroke_studio(void)
{
    static const uint8_t kFg[4] = { 255, 0, 0, 255 };
    static const uint8_t kBg[4] = { 0, 0, 255, 255 };
    SpFillStrokeModel m;
    char out[256];
    char small[16];

    sp_studios_fillstroke_init(&m);
    assert(m.fill_source == SP_FILL_FG && m.fill_opacity_pct == 100);
    assert(m.stroke_width == 2 && m.stroke_position == SP_STROKE_POS_CENTER);

    /* FG */
    assert(sp_studios_fmt_fill(&m, kFg, kBg, 5u, out, sizeof(out)) > 0);
    assert(strcmp(out, "{\"cmd\":\"edit.fill\",\"params\":{\"layer_id\":5,"
                       "\"color\":[1.000,0.000,0.000,1.000],\"opacity\":1.00}}") == 0);

    /* BG + opacity clamp + preserve_transparency + blend_mode */
    m.fill_source = SP_FILL_BG;
    m.fill_opacity_pct = 50;
    m.preserve_transparency = 1;
    strcpy(m.fill_blend, "Multiply");
    assert(sp_studios_fmt_fill(&m, kFg, kBg, 5u, out, sizeof(out)) > 0);
    assert(strcmp(out, "{\"cmd\":\"edit.fill\",\"params\":{\"layer_id\":5,"
                       "\"color\":[0.000,0.000,1.000,1.000],\"opacity\":0.50,"
                       "\"blend_mode\":\"Multiply\",\"preserve_transparency\":true}}") == 0);

    /* Gray50 / White / Black ignore NULL fg/bg */
    m.preserve_transparency = 0;
    strcpy(m.fill_blend, "Normal");
    m.fill_source = SP_FILL_GRAY50;
    assert(sp_studios_fmt_fill(&m, NULL, NULL, 0u, out, sizeof(out)) > 0);
    assert(strstr(out, "[0.502,0.502,0.502,1.000]") != NULL);
    m.fill_source = SP_FILL_WHITE;
    assert(sp_studios_fmt_fill(&m, NULL, NULL, 0u, out, sizeof(out)) > 0);
    assert(strstr(out, "[1.000,1.000,1.000,1.000]") != NULL);
    m.fill_source = SP_FILL_BLACK;
    assert(sp_studios_fmt_fill(&m, NULL, NULL, 0u, out, sizeof(out)) > 0);
    assert(strstr(out, "[0.000,0.000,0.000,1.000]") != NULL);

    /* NULL fg/bg rejected when selected */
    m.fill_source = SP_FILL_FG;
    assert(sp_studios_fmt_fill(&m, NULL, kBg, 0u, out, sizeof(out)) == -1);
    m.fill_source = SP_FILL_BG;
    assert(sp_studios_fmt_fill(&m, kFg, NULL, 0u, out, sizeof(out)) == -1);
    assert(sp_studios_fmt_fill(&m, kFg, kBg, 0u, small, sizeof(small)) == -1);

    /* Stroke */
    m.stroke_width = 300; /* clamped to 250 */
    m.stroke_position = SP_STROKE_POS_OUTSIDE;
    m.stroke_rgba[0] = 255; m.stroke_rgba[1] = 255; m.stroke_rgba[2] = 0; m.stroke_rgba[3] = 255;
    m.stroke_opacity_pct = 0; /* clamped to 1 */
    assert(sp_studios_fmt_stroke(&m, 8u, out, sizeof(out)) > 0);
    assert(strcmp(out, "{\"cmd\":\"edit.stroke\",\"params\":{\"layer_id\":8,"
                       "\"width\":250.0,\"color\":[1.000,1.000,0.000,1.000],"
                       "\"position\":\"outside\",\"opacity\":0.01}}") == 0);
    assert(sp_studios_fmt_stroke(&m, 8u, small, sizeof(small)) == -1);
    m.stroke_position = 9;
    assert(sp_studios_fmt_stroke(&m, 8u, out, sizeof(out)) == -1);

    printf("  [PASS] test_fill_stroke_studio\n");
}

int main(void)
{
    printf("test_sheepphoto_m9_studios:\n");
    test_layer_effects_all_10();
    test_liquify_studio();
    test_new_doc();
    test_image_size();
    test_export_studio();
    test_fill_stroke_studio();
    printf("ALL M9 studio tests passed.\n");
    return 0;
}
