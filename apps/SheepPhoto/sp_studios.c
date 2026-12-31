#include "sp_studios.h"

#include <limits.h>
#include <stdio.h>
#include <string.h>

/*
 * Pure-C11 M9 studio models and Retro68-safe JSON wire encoders.
 * All numeric output uses sp_fmt_u64 / sp_fmt_fixed (zero %f/%g/%e/%lld/%llu/%zu).
 */

/* --- Bounded JSON writer (fails closed on any truncation) --- */
typedef struct {
    char  *buf;
    size_t cap;
    size_t pos;
    int    err;
} SpBuf;

static void sb_init(SpBuf *b, char *out, size_t cap)
{
    b->buf = out;
    b->cap = cap;
    b->pos = 0u;
    b->err = (!out || cap == 0u) ? 1 : 0;
    if (!b->err) {
        b->buf[0] = '\0';
    }
}

static void sb_putc(SpBuf *b, char c)
{
    if (b->err) return;
    if (b->pos + 1u >= b->cap) {
        b->err = 1;
        return;
    }
    b->buf[b->pos++] = c;
}

static void sb_puts(SpBuf *b, const char *s)
{
    size_t n;
    if (b->err) return;
    if (!s) {
        b->err = 1;
        return;
    }
    n = strlen(s);
    if (n >= b->cap || b->pos >= b->cap - n) {
        b->err = 1;
        return;
    }
    memcpy(b->buf + b->pos, s, n);
    b->pos += n;
}

static void sb_put_jstr(SpBuf *b, const char *s)
{
    static const char kHex[] = "0123456789abcdef";
    const unsigned char *p;
    sb_putc(b, '"');
    if (b->err) return;
    if (!s) s = "";
    for (p = (const unsigned char *)s; *p != '\0' && !b->err; ++p) {
        unsigned char c = *p;
        if (c == '"') {
            sb_puts(b, "\\\"");
        } else if (c == '\\') {
            sb_puts(b, "\\\\");
        } else if (c == '\n') {
            sb_puts(b, "\\n");
        } else if (c == '\r') {
            sb_puts(b, "\\r");
        } else if (c == '\t') {
            sb_puts(b, "\\t");
        } else if (c < 0x20u) {
            sb_puts(b, "\\u00");
            sb_putc(b, kHex[(c >> 4) & 0x0fu]);
            sb_putc(b, kHex[c & 0x0fu]);
        } else {
            sb_putc(b, (char)c);
        }
    }
    sb_putc(b, '"');
}

static void sb_put_u64(SpBuf *b, uint64_t v)
{
    char tmp[24];
    sp_fmt_u64(tmp, v);
    sb_puts(b, tmp);
}

static void sb_put_i32(SpBuf *b, int32_t v)
{
    if (v < 0) {
        sb_putc(b, '-');
        sb_put_u64(b, (uint64_t)(-(int64_t)v));
    } else {
        sb_put_u64(b, (uint64_t)v);
    }
}

static void sb_put_fixed(SpBuf *b, double v, int decimals)
{
    char tmp[24];
    sp_fmt_fixed(tmp, v, decimals);
    sb_puts(b, tmp);
}

static void sb_put_bool(SpBuf *b, int v)
{
    sb_puts(b, v ? "true" : "false");
}

static void sb_put_rgba(SpBuf *b, const uint8_t rgba[4])
{
    int k;
    sb_putc(b, '[');
    for (k = 0; k < 4; ++k) {
        if (k > 0) sb_putc(b, ',');
        sb_put_fixed(b, (double)rgba[k] / 255.0, 3);
    }
    sb_putc(b, ']');
}

static int sb_finish(SpBuf *b)
{
    if (b->err || b->pos >= b->cap || b->pos > (size_t)INT_MAX) {
        if (b->buf && b->cap > 0u) {
            b->buf[0] = '\0';
        }
        return -1;
    }
    b->buf[b->pos] = '\0';
    return (int)b->pos;
}

static int clamp_i(int v, int lo, int hi)
{
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static void copy_str_capped(char *dst, size_t dst_cap, const char *src)
{
    size_t n;
    if (!dst || dst_cap == 0u) return;
    if (!src) {
        dst[0] = '\0';
        return;
    }
    n = strlen(src);
    if (n >= dst_cap) n = dst_cap - 1u;
    memcpy(dst, src, n);
    dst[n] = '\0';
}

/* ==========================================================================
 * 1. Layer Styles (all 10 m6.rs Effect variants)
 * ========================================================================== */

static const char *const kFxTypeKeys[SP_FX_COUNT] = {
    "dropShadow",
    "innerShadow",
    "outerGlow",
    "innerGlow",
    "bevelEmboss",
    "satin",
    "colorOverlay",
    "gradientOverlay",
    "patternOverlay",
    "stroke"
};

static const char *const kFxLabels[SP_FX_COUNT] = {
    "Drop Shadow",
    "Inner Shadow",
    "Outer Glow",
    "Inner Glow",
    "Bevel & Emboss",
    "Satin",
    "Color Overlay",
    "Gradient Overlay",
    "Pattern Overlay",
    "Stroke"
};

static const char *const kBevelStyleKeys[5] = {
    "innerBevel", "outerBevel", "emboss", "pillowEmboss", "strokeEmboss"
};

static const char *const kBevelTechKeys[3] = {
    "smooth", "chiselHard", "chiselSoft"
};

static const char *const kGlowSrcKeys[2] = {
    "edge", "center"
};

static const char *const kGradStyleKeys[5] = {
    "linear", "radial", "angle", "reflected", "diamond"
};

static const char *const kStrokePosKeys[3] = {
    "inside", "center", "outside"
};

const char *sp_studios_effect_type_key(int fx_idx)
{
    if (fx_idx < 0 || fx_idx >= SP_FX_COUNT) return "";
    return kFxTypeKeys[fx_idx];
}

const char *sp_studios_effect_label(int fx_idx)
{
    if (fx_idx < 0 || fx_idx >= SP_FX_COUNT) return "";
    return kFxLabels[fx_idx];
}

const char *sp_studios_bevel_style_key(int style)
{
    if (style < 0 || style >= 5) return kBevelStyleKeys[0];
    return kBevelStyleKeys[style];
}

const char *sp_studios_bevel_tech_key(int tech)
{
    if (tech < 0 || tech >= 3) return kBevelTechKeys[0];
    return kBevelTechKeys[tech];
}

const char *sp_studios_glow_source_key(int src)
{
    if (src < 0 || src >= 2) return kGlowSrcKeys[0];
    return kGlowSrcKeys[src];
}

const char *sp_studios_grad_style_key(int style)
{
    if (style < 0 || style >= 5) return kGradStyleKeys[0];
    return kGradStyleKeys[style];
}

const char *sp_studios_stroke_pos_key(int pos)
{
    if (pos < 0 || pos >= 3) return kStrokePosKeys[SP_STROKE_POS_OUTSIDE];
    return kStrokePosKeys[pos];
}

static void init_rgba(uint8_t dst[4], uint8_t r, uint8_t g, uint8_t b, uint8_t a)
{
    dst[0] = r;
    dst[1] = g;
    dst[2] = b;
    dst[3] = a;
}

void sp_studios_effects_init(SpLayerEffectsModel *m)
{
    int i;
    if (!m) return;
    memset(m, 0, sizeof(*m));
    m->enabled = 1;

    for (i = 0; i < SP_FX_COUNT; ++i) {
        SpEffectParams *fx = &m->effects[i];
        fx->enabled = 0;
        copy_str_capped(fx->blend, sizeof(fx->blend), "Normal");
        fx->opacity_pct = 100;
        init_rgba(fx->color, 0, 0, 0, 255);
        fx->angle = 120;
        fx->use_global_light = 0;
        fx->distance = 5;
        fx->spread_pct = 0;
        fx->size = 5;
        fx->anti_alias = 0;
        fx->noise_pct = 0;
        fx->knocks_out = 1;
        fx->range_pct = 50;
        fx->jitter_pct = 0;
        fx->glow_source = SP_GLOW_SRC_EDGE;
        fx->bevel_style = SP_BEVEL_INNER;
        fx->bevel_technique = SP_BEVEL_TECH_SMOOTH;
        fx->depth_pct = 100; /* 1.00 in m6.rs (range 0.0..10.0) */
        fx->bevel_up = 1;
        fx->soften = 0;
        fx->altitude = 30;
        init_rgba(fx->highlight_color, 255, 255, 255, 255);
        init_rgba(fx->shadow_color, 0, 0, 0, 255);
        fx->invert = 1;
        fx->grad_style = SP_GRAD_STYLE_LINEAR;
        fx->grad_scale_pct = 100; /* 1.00 in m6.rs (range 0.1..10.0) */
        fx->grad_reverse = 0;
        fx->dither = 0;
        fx->stop_count = 2;
        fx->stops[0].pos_pct = 0;
        init_rgba(fx->stops[0].color, 0, 0, 0, 255);
        fx->stops[1].pos_pct = 100;
        init_rgba(fx->stops[1].color, 255, 255, 255, 255);
        copy_str_capped(fx->pattern_name, sizeof(fx->pattern_name), "Pattern");
        fx->pattern_id[0] = '\0';
        fx->pattern_scale_pct = 100; /* 1.00 in m6.rs (range 0.01..10.0) */
        fx->pattern_link = 1;
        fx->stroke_position = SP_STROKE_POS_OUTSIDE;
    }

    /* Per-variant defaults matching apps/SheepPhoto/engine/src/m6.rs parse_effect. */
    copy_str_capped(m->effects[SP_FX_DROP_SHADOW].blend, sizeof(m->effects[0].blend), "Multiply");
    m->effects[SP_FX_DROP_SHADOW].opacity_pct = 75;
    m->effects[SP_FX_DROP_SHADOW].knocks_out = 1;

    copy_str_capped(m->effects[SP_FX_INNER_SHADOW].blend, sizeof(m->effects[0].blend), "Multiply");
    m->effects[SP_FX_INNER_SHADOW].opacity_pct = 75;
    m->effects[SP_FX_INNER_SHADOW].knocks_out = 0;

    copy_str_capped(m->effects[SP_FX_OUTER_GLOW].blend, sizeof(m->effects[0].blend), "Screen");
    m->effects[SP_FX_OUTER_GLOW].opacity_pct = 75;
    init_rgba(m->effects[SP_FX_OUTER_GLOW].color, 255, 255, 179, 255); /* ~[1,1,0.7,1] */

    copy_str_capped(m->effects[SP_FX_INNER_GLOW].blend, sizeof(m->effects[0].blend), "Screen");
    m->effects[SP_FX_INNER_GLOW].opacity_pct = 75;
    init_rgba(m->effects[SP_FX_INNER_GLOW].color, 255, 255, 179, 255);

    copy_str_capped(m->effects[SP_FX_SATIN].blend, sizeof(m->effects[0].blend), "Multiply");
    m->effects[SP_FX_SATIN].opacity_pct = 50;
    m->effects[SP_FX_SATIN].angle = 19;
    m->effects[SP_FX_SATIN].distance = 11;
    m->effects[SP_FX_SATIN].size = 14;
    m->effects[SP_FX_SATIN].invert = 1;

    init_rgba(m->effects[SP_FX_COLOR_OVERLAY].color, 255, 0, 0, 255);

    m->effects[SP_FX_GRADIENT_OVERLAY].angle = 90;

    m->effects[SP_FX_PATTERN_OVERLAY].angle = 0;

    m->effects[SP_FX_STROKE].size = 3;
    m->effects[SP_FX_STROKE].stroke_position = SP_STROKE_POS_OUTSIDE;
}

static void fmt_fx_common(SpBuf *b, int fx_idx, const SpEffectParams *fx)
{
    const char *blend = (fx->blend[0] != '\0') ? fx->blend : "Normal";
    sb_puts(b, "{\"type\":\"");
    sb_puts(b, kFxTypeKeys[fx_idx]);
    sb_puts(b, "\",\"enabled\":");
    sb_put_bool(b, fx->enabled);
    sb_puts(b, ",\"blend\":");
    sb_put_jstr(b, blend);
    sb_puts(b, ",\"opacity\":");
    sb_put_fixed(b, (double)clamp_i(fx->opacity_pct, 0, 100) / 100.0, 2);
}

static void fmt_single_effect(SpBuf *b, int fx_idx, const SpEffectParams *fx)
{
    int i;
    switch (fx_idx) {
    case SP_FX_DROP_SHADOW:
        fmt_fx_common(b, fx_idx, fx);
        sb_puts(b, ",\"color\":");
        sb_put_rgba(b, fx->color);
        sb_puts(b, ",\"angle\":");
        sb_put_i32(b, clamp_i(fx->angle, -360, 360));
        sb_puts(b, ",\"use_global_light\":");
        sb_put_bool(b, fx->use_global_light);
        sb_puts(b, ",\"distance\":");
        sb_put_i32(b, clamp_i(fx->distance, 0, 250));
        sb_puts(b, ",\"spread\":");
        sb_put_fixed(b, (double)clamp_i(fx->spread_pct, 0, 100) / 100.0, 2);
        sb_puts(b, ",\"size\":");
        sb_put_i32(b, clamp_i(fx->size, 0, 250));
        sb_puts(b, ",\"anti_alias\":");
        sb_put_bool(b, fx->anti_alias);
        sb_puts(b, ",\"noise\":");
        sb_put_fixed(b, (double)clamp_i(fx->noise_pct, 0, 100) / 100.0, 2);
        sb_puts(b, ",\"knocks_out\":");
        sb_put_bool(b, fx->knocks_out);
        sb_putc(b, '}');
        break;
    case SP_FX_INNER_SHADOW:
        fmt_fx_common(b, fx_idx, fx);
        sb_puts(b, ",\"color\":");
        sb_put_rgba(b, fx->color);
        sb_puts(b, ",\"angle\":");
        sb_put_i32(b, clamp_i(fx->angle, -360, 360));
        sb_puts(b, ",\"use_global_light\":");
        sb_put_bool(b, fx->use_global_light);
        sb_puts(b, ",\"distance\":");
        sb_put_i32(b, clamp_i(fx->distance, 0, 250));
        sb_puts(b, ",\"choke\":");
        sb_put_fixed(b, (double)clamp_i(fx->spread_pct, 0, 100) / 100.0, 2);
        sb_puts(b, ",\"size\":");
        sb_put_i32(b, clamp_i(fx->size, 0, 250));
        sb_puts(b, ",\"anti_alias\":");
        sb_put_bool(b, fx->anti_alias);
        sb_puts(b, ",\"noise\":");
        sb_put_fixed(b, (double)clamp_i(fx->noise_pct, 0, 100) / 100.0, 2);
        sb_putc(b, '}');
        break;
    case SP_FX_OUTER_GLOW:
        fmt_fx_common(b, fx_idx, fx);
        sb_puts(b, ",\"color\":");
        sb_put_rgba(b, fx->color);
        sb_puts(b, ",\"spread\":");
        sb_put_fixed(b, (double)clamp_i(fx->spread_pct, 0, 100) / 100.0, 2);
        sb_puts(b, ",\"size\":");
        sb_put_i32(b, clamp_i(fx->size, 0, 250));
        sb_puts(b, ",\"range\":");
        sb_put_fixed(b, (double)clamp_i(fx->range_pct, 1, 100) / 100.0, 2);
        sb_puts(b, ",\"jitter\":");
        sb_put_fixed(b, (double)clamp_i(fx->jitter_pct, 0, 100) / 100.0, 2);
        sb_puts(b, ",\"noise\":");
        sb_put_fixed(b, (double)clamp_i(fx->noise_pct, 0, 100) / 100.0, 2);
        sb_putc(b, '}');
        break;
    case SP_FX_INNER_GLOW:
        fmt_fx_common(b, fx_idx, fx);
        sb_puts(b, ",\"color\":");
        sb_put_rgba(b, fx->color);
        sb_puts(b, ",\"choke\":");
        sb_put_fixed(b, (double)clamp_i(fx->spread_pct, 0, 100) / 100.0, 2);
        sb_puts(b, ",\"size\":");
        sb_put_i32(b, clamp_i(fx->size, 0, 250));
        sb_puts(b, ",\"range\":");
        sb_put_fixed(b, (double)clamp_i(fx->range_pct, 1, 100) / 100.0, 2);
        sb_puts(b, ",\"jitter\":");
        sb_put_fixed(b, (double)clamp_i(fx->jitter_pct, 0, 100) / 100.0, 2);
        sb_puts(b, ",\"noise\":");
        sb_put_fixed(b, (double)clamp_i(fx->noise_pct, 0, 100) / 100.0, 2);
        sb_puts(b, ",\"source\":\"");
        sb_puts(b, sp_studios_glow_source_key(fx->glow_source));
        sb_puts(b, "\"}");
        break;
    case SP_FX_BEVEL_EMBOSS:
        sb_puts(b, "{\"type\":\"bevelEmboss\",\"enabled\":");
        sb_put_bool(b, fx->enabled);
        sb_puts(b, ",\"style\":\"");
        sb_puts(b, sp_studios_bevel_style_key(fx->bevel_style));
        sb_puts(b, "\",\"technique\":\"");
        sb_puts(b, sp_studios_bevel_tech_key(fx->bevel_technique));
        sb_puts(b, "\",\"depth\":");
        sb_put_fixed(b, (double)clamp_i(fx->depth_pct, 0, 1000) / 100.0, 2);
        sb_puts(b, ",\"up\":");
        sb_put_bool(b, fx->bevel_up);
        sb_puts(b, ",\"size\":");
        sb_put_i32(b, clamp_i(fx->size, 0, 250));
        sb_puts(b, ",\"soften\":");
        sb_put_i32(b, clamp_i(fx->soften, 0, 16));
        sb_puts(b, ",\"angle\":");
        sb_put_i32(b, clamp_i(fx->angle, -360, 360));
        sb_puts(b, ",\"altitude\":");
        sb_put_i32(b, clamp_i(fx->altitude, 0, 90));
        sb_puts(b, ",\"highlight_color\":");
        sb_put_rgba(b, fx->highlight_color);
        sb_puts(b, ",\"shadow_color\":");
        sb_put_rgba(b, fx->shadow_color);
        sb_putc(b, '}');
        break;
    case SP_FX_SATIN:
        fmt_fx_common(b, fx_idx, fx);
        sb_puts(b, ",\"color\":");
        sb_put_rgba(b, fx->color);
        sb_puts(b, ",\"angle\":");
        sb_put_i32(b, clamp_i(fx->angle, -360, 360));
        sb_puts(b, ",\"distance\":");
        sb_put_i32(b, clamp_i(fx->distance, 0, 250));
        sb_puts(b, ",\"size\":");
        sb_put_i32(b, clamp_i(fx->size, 0, 250));
        sb_puts(b, ",\"invert\":");
        sb_put_bool(b, fx->invert);
        sb_putc(b, '}');
        break;
    case SP_FX_COLOR_OVERLAY:
        fmt_fx_common(b, fx_idx, fx);
        sb_puts(b, ",\"color\":");
        sb_put_rgba(b, fx->color);
        sb_putc(b, '}');
        break;
    case SP_FX_GRADIENT_OVERLAY:
        fmt_fx_common(b, fx_idx, fx);
        sb_puts(b, ",\"dither\":");
        sb_put_bool(b, fx->dither);
        sb_puts(b, ",\"gradient\":{\"style\":\"");
        sb_puts(b, sp_studios_grad_style_key(fx->grad_style));
        sb_puts(b, "\",\"angle\":");
        sb_put_i32(b, clamp_i(fx->angle, -360, 360));
        sb_puts(b, ",\"scale\":");
        sb_put_fixed(b, (double)clamp_i(fx->grad_scale_pct, 10, 1000) / 100.0, 2);
        sb_puts(b, ",\"reverse\":");
        sb_put_bool(b, fx->grad_reverse);
        if (fx->stop_count > 0) {
            int sc = clamp_i(fx->stop_count, 1, SP_STUDIOS_FX_MAX_STOPS);
            sb_puts(b, ",\"stops\":[");
            for (i = 0; i < sc; ++i) {
                if (i > 0) sb_putc(b, ',');
                sb_puts(b, "{\"pos\":");
                sb_put_fixed(b, (double)clamp_i(fx->stops[i].pos_pct, 0, 100) / 100.0, 2);
                sb_puts(b, ",\"color\":");
                sb_put_rgba(b, fx->stops[i].color);
                sb_putc(b, '}');
            }
            sb_putc(b, ']');
        }
        sb_puts(b, "}}");
        break;
    case SP_FX_PATTERN_OVERLAY:
        fmt_fx_common(b, fx_idx, fx);
        sb_puts(b, ",\"name\":");
        sb_put_jstr(b, (fx->pattern_name[0] != '\0') ? fx->pattern_name : "Pattern");
        sb_puts(b, ",\"id\":");
        sb_put_jstr(b, fx->pattern_id);
        sb_puts(b, ",\"scale\":");
        sb_put_fixed(b, (double)clamp_i(fx->pattern_scale_pct, 1, 1000) / 100.0, 2);
        sb_puts(b, ",\"angle\":");
        sb_put_i32(b, clamp_i(fx->angle, -360, 360));
        sb_puts(b, ",\"link\":");
        sb_put_bool(b, fx->pattern_link);
        sb_putc(b, '}');
        break;
    case SP_FX_STROKE:
        fmt_fx_common(b, fx_idx, fx);
        sb_puts(b, ",\"size\":");
        sb_put_i32(b, clamp_i(fx->size, 0, 250));
        sb_puts(b, ",\"position\":\"");
        sb_puts(b, sp_studios_stroke_pos_key(fx->stroke_position));
        sb_puts(b, "\",\"color\":");
        sb_put_rgba(b, fx->color);
        sb_putc(b, '}');
        break;
    default:
        b->err = 1;
        break;
    }
}

int sp_studios_fmt_set_effects(const SpLayerEffectsModel *m, uint64_t layer_id,
                               char *out, size_t cap)
{
    SpBuf b;
    int i;
    int emitted = 0;
    if (!m || !out || cap == 0u) return -1;
    sb_init(&b, out, cap);
    sb_puts(&b, "{\"cmd\":\"layer.setEffects\",\"params\":{");
    if (layer_id != 0u) {
        sb_puts(&b, "\"layer_id\":");
        sb_put_u64(&b, layer_id);
        sb_putc(&b, ',');
    }
    sb_puts(&b, "\"enabled\":");
    sb_put_bool(&b, m->enabled);
    sb_puts(&b, ",\"effects\":[");
    for (i = 0; i < SP_FX_COUNT && !b.err; ++i) {
        if (!m->effects[i].enabled) continue;
        if (emitted > 0) sb_putc(&b, ',');
        fmt_single_effect(&b, i, &m->effects[i]);
        emitted++;
    }
    sb_puts(&b, "]}}");
    return sb_finish(&b);
}

int sp_studios_fmt_clear_effects(uint64_t layer_id, char *out, size_t cap)
{
    SpBuf b;
    if (!out || cap == 0u) return -1;
    sb_init(&b, out, cap);
    sb_puts(&b, "{\"cmd\":\"layer.clearEffects\",\"params\":{");
    if (layer_id != 0u) {
        sb_puts(&b, "\"layer_id\":");
        sb_put_u64(&b, layer_id);
    }
    sb_puts(&b, "}}");
    return sb_finish(&b);
}

/* ==========================================================================
 * 2. Liquify Studio (all 10 LiquifyTool entries)
 * ========================================================================== */

static const char *const kLiqToolNames[SP_LIQ_TOOL_COUNT] = {
    "Forward Warp",
    "Reconstruct",
    "Smooth",
    "Twirl Clockwise",
    "Pucker",
    "Bloat",
    "Push Left",
    "Freeze Mask",
    "Thaw Mask",
    "Lasso Mask"
};

static const char *const kLiqToolKeys[SP_LIQ_TOOL_COUNT] = {
    "forwardWarp",
    "reconstruct",
    "smooth",
    "twirlCw",
    "pucker",
    "bloat",
    "pushLeft",
    "freeze",
    "thaw",
    "lassoMask"
};

void sp_studios_liquify_init(SpLiquifyModel *m)
{
    if (!m) return;
    /* Defaults match apps/SheepPhoto/engine/src/m6.rs exec_liquify_stroke. */
    m->tool = SP_LIQ_FORWARD_WARP;
    m->size = 60;
    m->density = 50;
    m->pressure = 100;
    m->rate = 80;
}

const char *sp_studios_liquify_tool_name(int tool)
{
    if (tool < 0 || tool >= SP_LIQ_TOOL_COUNT) return "";
    return kLiqToolNames[tool];
}

const char *sp_studios_liquify_tool_key(int tool)
{
    if (tool < 0 || tool >= SP_LIQ_TOOL_COUNT) return "";
    return kLiqToolKeys[tool];
}

int sp_studios_fmt_liquify_begin(uint64_t layer_id, char *out, size_t cap)
{
    SpBuf b;
    if (!out || cap == 0u) return -1;
    sb_init(&b, out, cap);
    sb_puts(&b, "{\"cmd\":\"liquify.begin\",\"params\":{");
    if (layer_id != 0u) {
        sb_puts(&b, "\"layer_id\":");
        sb_put_u64(&b, layer_id);
    }
    sb_puts(&b, "}}");
    return sb_finish(&b);
}

static int pt_finite_bounded(float v)
{
    if (!(v == v)) return 0; /* NaN */
    if (v < -10000000.0f || v > 10000000.0f) return 0;
    return 1;
}

int sp_studios_fmt_liquify_stroke(const SpLiquifyModel *m,
                                  const float (*pts)[2], size_t count,
                                  char *out, size_t cap)
{
    SpBuf b;
    size_t i;
    if (!m || !out || cap == 0u) return -1;
    if (m->tool < 0 || m->tool >= SP_LIQ_TOOL_COUNT) return -1;
    if (count > 0u && !pts) return -1;

    sb_init(&b, out, cap);
    sb_puts(&b, "{\"cmd\":\"liquify.stroke\",\"params\":{\"tool\":\"");
    sb_puts(&b, kLiqToolKeys[m->tool]);
    sb_puts(&b, "\",\"size\":");
    sb_put_i32(&b, clamp_i(m->size, SP_LIQ_SIZE_MIN, SP_LIQ_SIZE_MAX));
    sb_puts(&b, ",\"density\":");
    sb_put_i32(&b, clamp_i(m->density, 0, 100));
    sb_puts(&b, ",\"pressure\":");
    sb_put_i32(&b, clamp_i(m->pressure, 0, 100));
    sb_puts(&b, ",\"rate\":");
    sb_put_i32(&b, clamp_i(m->rate, 0, 100));
    sb_puts(&b, ",\"points\":[");
    for (i = 0u; i < count && !b.err; ++i) {
        if (!pt_finite_bounded(pts[i][0]) || !pt_finite_bounded(pts[i][1])) {
            b.err = 1;
            break;
        }
        if (i > 0u) sb_putc(&b, ',');
        sb_putc(&b, '[');
        sb_put_fixed(&b, (double)pts[i][0], 1);
        sb_putc(&b, ',');
        sb_put_fixed(&b, (double)pts[i][1], 1);
        sb_putc(&b, ']');
    }
    sb_puts(&b, "]}}");
    return sb_finish(&b);
}

int sp_studios_fmt_liquify_commit(char *out, size_t cap)
{
    SpBuf b;
    if (!out || cap == 0u) return -1;
    sb_init(&b, out, cap);
    sb_puts(&b, "{\"cmd\":\"liquify.commit\",\"params\":{}}");
    return sb_finish(&b);
}

int sp_studios_fmt_liquify_cancel(char *out, size_t cap)
{
    SpBuf b;
    if (!out || cap == 0u) return -1;
    sb_init(&b, out, cap);
    sb_puts(&b, "{\"cmd\":\"liquify.cancel\",\"params\":{}}");
    return sb_finish(&b);
}

/* ==========================================================================
 * 3. New Document
 * ========================================================================== */

typedef struct {
    const char *label;
    int w;
    int h;
    int dpi;
} SpNewDocPreset;

static const SpNewDocPreset kNewDocPresets[SP_NEWDOC_PRESET_COUNT] = {
    { "512 x 512",       512,  512,  72 },
    { "640 x 480",       640,  480,  72 },
    { "800 x 600",       800,  600,  72 },
    { "1024 x 768",     1024,  768,  72 },
    { "1920 x 1080",    1920, 1080,  72 },
    { "Letter 300 DPI", 2550, 3300, 300 }
};

static const char *const kUnitLabels[3] = { "px", "in", "cm" };
static const char *const kBgLabels[4]   = { "White", "Black", "Transparent", "Background" };

void sp_studios_newdoc_init(SpNewDocModel *m)
{
    if (!m) return;
    memset(m, 0, sizeof(*m));
    m->preset = SP_NEWDOC_PRESET_1024x768;
    m->unit = SP_UNIT_PX;
    m->dpi = 72;
    m->width_x100 = 1024 * 100;
    m->height_x100 = 768 * 100;
    m->bg = SP_NEWDOC_BG_WHITE;
    init_rgba(m->bg_rgba, 255, 255, 255, 255);
    copy_str_capped(m->name, sizeof(m->name), "Untitled");
}

int sp_studios_newdoc_apply_preset(SpNewDocModel *m, int preset_idx)
{
    if (!m || preset_idx < 0 || preset_idx >= SP_NEWDOC_PRESET_COUNT) return 0;
    m->preset = preset_idx;
    m->unit = SP_UNIT_PX;
    m->dpi = kNewDocPresets[preset_idx].dpi;
    m->width_x100 = (int32_t)kNewDocPresets[preset_idx].w * 100;
    m->height_x100 = (int32_t)kNewDocPresets[preset_idx].h * 100;
    return 1;
}

const char *sp_studios_newdoc_preset_label(int preset_idx)
{
    if (preset_idx < 0 || preset_idx >= SP_NEWDOC_PRESET_COUNT) return "";
    return kNewDocPresets[preset_idx].label;
}

const char *sp_studios_newdoc_unit_label(int unit)
{
    if (unit < 0 || unit >= 3) return kUnitLabels[0];
    return kUnitLabels[unit];
}

const char *sp_studios_newdoc_bg_label(int bg)
{
    if (bg < 0 || bg >= 4) return kBgLabels[0];
    return kBgLabels[bg];
}

static int convert_unit_x100_to_px(int32_t val_x100, int unit, int dpi)
{
    int64_t num;
    int64_t px;
    int64_t d = (int64_t)clamp_i(dpi, 1, 2400);
    if (val_x100 <= 0) return SP_STUDIOS_MIN_DIM;

    switch (unit) {
    case SP_UNIT_IN:
        /* px = round((val_x100 / 100) * dpi) */
        num = (int64_t)val_x100 * d + 50;
        px = num / 100;
        break;
    case SP_UNIT_CM:
        /* 1 in = 2.54 cm -> px = round((val_x100 / 254) * dpi) */
        num = (int64_t)val_x100 * d + 127;
        px = num / 254;
        break;
    case SP_UNIT_PX:
    default:
        px = ((int64_t)val_x100 + 50) / 100;
        break;
    }

    if (px < (int64_t)SP_STUDIOS_MIN_DIM) return SP_STUDIOS_MIN_DIM;
    if (px > (int64_t)SP_STUDIOS_MAX_DIM) return SP_STUDIOS_MAX_DIM;
    return (int)px;
}

void sp_studios_newdoc_px_dims(const SpNewDocModel *m, int *out_w, int *out_h)
{
    int w = SP_STUDIOS_MIN_DIM;
    int h = SP_STUDIOS_MIN_DIM;
    if (m) {
        w = convert_unit_x100_to_px(m->width_x100, m->unit, m->dpi);
        h = convert_unit_x100_to_px(m->height_x100, m->unit, m->dpi);
    }
    if (out_w) *out_w = w;
    if (out_h) *out_h = h;
}

int sp_studios_fmt_new_doc(const SpNewDocModel *m, char *out, size_t cap)
{
    SpBuf b;
    int w, h, dpi;
    if (!m || !out || cap == 0u) return -1;
    sp_studios_newdoc_px_dims(m, &w, &h);
    dpi = clamp_i(m->dpi, 1, 2400);

    sb_init(&b, out, cap);
    sb_puts(&b, "{\"cmd\":\"document.new\",\"params\":{\"w\":");
    sb_put_i32(&b, w);
    sb_puts(&b, ",\"h\":");
    sb_put_i32(&b, h);
    sb_puts(&b, ",\"dpi\":");
    sb_put_i32(&b, dpi);
    sb_puts(&b, ",\"fill\":");
    switch (m->bg) {
    case SP_NEWDOC_BG_BLACK:
        sb_puts(&b, "\"black\"");
        break;
    case SP_NEWDOC_BG_TRANSPARENT:
        sb_puts(&b, "\"transparent\"");
        break;
    case SP_NEWDOC_BG_BACKGROUND:
        sb_put_rgba(&b, m->bg_rgba);
        break;
    case SP_NEWDOC_BG_WHITE:
    default:
        sb_puts(&b, "\"white\"");
        break;
    }
    if (m->name[0] != '\0') {
        sb_puts(&b, ",\"name\":");
        sb_put_jstr(&b, m->name);
    }
    sb_puts(&b, "}}");
    return sb_finish(&b);
}

/* ==========================================================================
 * 4. Image Size (aspect lock + engine.rs Resample enum + 64-bit KiB estimate)
 * ========================================================================== */

static const char *const kResampleKeys[SP_RESAMPLE_COUNT] = {
    "bicubic",
    "bilinear",
    "nearest",
    "bicubicSmoother",
    "bicubicSharper",
    "bicubicAutomatic"
};

static const char *const kResampleLabels[SP_RESAMPLE_COUNT] = {
    "Bicubic",
    "Bilinear",
    "Nearest Neighbor",
    "Bicubic Smoother",
    "Bicubic Sharper",
    "Bicubic Automatic"
};

void sp_imgsize_init(SpImageSizeModel *m, int cur_w, int cur_h)
{
    if (!m) return;
    m->orig_w = clamp_i(cur_w, SP_STUDIOS_MIN_DIM, SP_STUDIOS_MAX_DIM);
    m->orig_h = clamp_i(cur_h, SP_STUDIOS_MIN_DIM, SP_STUDIOS_MAX_DIM);
    m->new_w = m->orig_w;
    m->new_h = m->orig_h;
    m->constrain_proportions = 1;
    m->resample = SP_RESAMPLE_BICUBIC;
}

void sp_imgsize_set_w(SpImageSizeModel *m, int new_w)
{
    int w;
    if (!m) return;
    w = clamp_i(new_w, SP_STUDIOS_MIN_DIM, SP_STUDIOS_MAX_DIM);
    m->new_w = w;
    if (m->constrain_proportions) {
        uint64_t ow = (uint64_t)clamp_i(m->orig_w, SP_STUDIOS_MIN_DIM, SP_STUDIOS_MAX_DIM);
        uint64_t oh = (uint64_t)clamp_i(m->orig_h, SP_STUDIOS_MIN_DIM, SP_STUDIOS_MAX_DIM);
        uint64_t h = ((uint64_t)w * oh + (ow / 2u)) / ow;
        if (h < (uint64_t)SP_STUDIOS_MIN_DIM) h = (uint64_t)SP_STUDIOS_MIN_DIM;
        if (h > (uint64_t)SP_STUDIOS_MAX_DIM) h = (uint64_t)SP_STUDIOS_MAX_DIM;
        m->new_h = (int)h;
    }
}

void sp_imgsize_set_h(SpImageSizeModel *m, int new_h)
{
    int h;
    if (!m) return;
    h = clamp_i(new_h, SP_STUDIOS_MIN_DIM, SP_STUDIOS_MAX_DIM);
    m->new_h = h;
    if (m->constrain_proportions) {
        uint64_t ow = (uint64_t)clamp_i(m->orig_w, SP_STUDIOS_MIN_DIM, SP_STUDIOS_MAX_DIM);
        uint64_t oh = (uint64_t)clamp_i(m->orig_h, SP_STUDIOS_MIN_DIM, SP_STUDIOS_MAX_DIM);
        uint64_t w = ((uint64_t)h * ow + (oh / 2u)) / oh;
        if (w < (uint64_t)SP_STUDIOS_MIN_DIM) w = (uint64_t)SP_STUDIOS_MIN_DIM;
        if (w > (uint64_t)SP_STUDIOS_MAX_DIM) w = (uint64_t)SP_STUDIOS_MAX_DIM;
        m->new_w = (int)w;
    }
}

const char *sp_imgsize_resample_key(int resample)
{
    if (resample < 0 || resample >= SP_RESAMPLE_COUNT) return kResampleKeys[SP_RESAMPLE_BICUBIC];
    return kResampleKeys[resample];
}

const char *sp_imgsize_resample_label(int resample)
{
    if (resample < 0 || resample >= SP_RESAMPLE_COUNT) return kResampleLabels[SP_RESAMPLE_BICUBIC];
    return kResampleLabels[resample];
}

uint64_t sp_imgsize_est_kib(int w, int h)
{
    uint64_t uw, uh, max_px, bytes;
    if (w <= 0 || h <= 0) return 0u;
    uw = (uint64_t)w;
    uh = (uint64_t)h;
    max_px = UINT64_MAX / 4u;
    if (uw > max_px / uh) {
        return UINT64_MAX / 1024u;
    }
    bytes = uw * uh * 4u;
    return (bytes / 1024u) + ((bytes % 1024u != 0u) ? 1u : 0u);
}

int sp_studios_fmt_image_size(const SpImageSizeModel *m, char *out, size_t cap)
{
    SpBuf b;
    int w, h;
    if (!m || !out || cap == 0u) return -1;
    w = clamp_i(m->new_w, SP_STUDIOS_MIN_DIM, SP_STUDIOS_MAX_DIM);
    h = clamp_i(m->new_h, SP_STUDIOS_MIN_DIM, SP_STUDIOS_MAX_DIM);

    sb_init(&b, out, cap);
    sb_puts(&b, "{\"cmd\":\"document.resize\",\"params\":{\"w\":");
    sb_put_i32(&b, w);
    sb_puts(&b, ",\"h\":");
    sb_put_i32(&b, h);
    sb_puts(&b, ",\"resample\":\"");
    sb_puts(&b, sp_imgsize_resample_key(m->resample));
    sb_puts(&b, "\"}}");
    return sb_finish(&b);
}

/* ==========================================================================
 * 5. Export / Save for Web (CAPABILITY-MATRIX.md stream kinds 4/6/8/10/14)
 * ========================================================================== */

static const uint32_t kExportKinds[SP_EXPORT_COUNT] = {
    SP_STREAM_KIND_EXPORT_PNG,  /* 4 */
    SP_STREAM_KIND_EXPORT_JPEG, /* 6 */
    SP_STREAM_KIND_EXPORT_TIFF, /* 8 */
    SP_STREAM_KIND_EXPORT_WEBP, /* 10 */
    SP_STREAM_KIND_EXPORT_PSD   /* 14 */
};

static const char *const kExportExts[SP_EXPORT_COUNT] = {
    "png", "jpg", "tif", "webp", "psd"
};

static const char *const kExportLabels[SP_EXPORT_COUNT] = {
    "PNG", "JPEG", "TIFF", "WebP", "PSD"
};

void sp_studios_export_init(SpExportModel *m)
{
    if (!m) return;
    m->fmt = SP_EXPORT_PNG;
    m->quality = 85;
    m->lossless = 0;
    m->force_psb = 0;
}

uint32_t sp_studios_export_stream_kind(int fmt)
{
    if (fmt < 0 || fmt >= SP_EXPORT_COUNT) return 0u;
    return kExportKinds[fmt];
}

const char *sp_studios_export_ext(int fmt)
{
    if (fmt < 0 || fmt >= SP_EXPORT_COUNT) return "";
    return kExportExts[fmt];
}

const char *sp_studios_export_label(int fmt)
{
    if (fmt < 0 || fmt >= SP_EXPORT_COUNT) return "";
    return kExportLabels[fmt];
}

int sp_studios_fmt_export_meta(const SpExportModel *m, char *out, size_t cap)
{
    SpBuf b;
    if (!m || !out || cap == 0u) return -1;
    if (m->fmt < 0 || m->fmt >= SP_EXPORT_COUNT) return -1;

    sb_init(&b, out, cap);
    switch (m->fmt) {
    case SP_EXPORT_JPEG:
        sb_puts(&b, "{\"quality\":");
        sb_put_i32(&b, clamp_i(m->quality, 1, 100));
        sb_putc(&b, '}');
        break;
    case SP_EXPORT_WEBP:
        sb_puts(&b, "{\"quality\":");
        sb_put_i32(&b, clamp_i(m->quality, 1, 100));
        sb_puts(&b, ",\"lossless\":");
        sb_put_bool(&b, m->lossless);
        sb_putc(&b, '}');
        break;
    case SP_EXPORT_PSD:
        sb_puts(&b, "{\"force_psb\":");
        sb_put_bool(&b, m->force_psb);
        sb_putc(&b, '}');
        break;
    case SP_EXPORT_PNG:
    case SP_EXPORT_TIFF:
    default:
        sb_puts(&b, "{}");
        break;
    }
    return sb_finish(&b);
}

/* ==========================================================================
 * 6. Fill / Stroke (edit.fill / edit.stroke matching m6.rs verbatim)
 * ========================================================================== */

static const char *const kFillSrcLabels[SP_FILL_SOURCE_COUNT] = {
    "Foreground Color",
    "Background Color",
    "50% Gray",
    "White",
    "Black"
};

static const char *const kFillSrcKeys[SP_FILL_SOURCE_COUNT] = {
    "fg", "bg", "gray50", "white", "black"
};

void sp_studios_fillstroke_init(SpFillStrokeModel *m)
{
    if (!m) return;
    memset(m, 0, sizeof(*m));
    m->fill_source = SP_FILL_FG;
    m->fill_opacity_pct = 100;
    copy_str_capped(m->fill_blend, sizeof(m->fill_blend), "Normal");
    m->preserve_transparency = 0;
    m->stroke_width = 2;
    m->stroke_position = SP_STROKE_POS_CENTER;
    init_rgba(m->stroke_rgba, 0, 0, 0, 255);
    m->stroke_opacity_pct = 100;
}

const char *sp_studios_fill_source_label(int src)
{
    if (src < 0 || src >= SP_FILL_SOURCE_COUNT) return "";
    return kFillSrcLabels[src];
}

const char *sp_studios_fill_source_key(int src)
{
    if (src < 0 || src >= SP_FILL_SOURCE_COUNT) return "";
    return kFillSrcKeys[src];
}

int sp_studios_fmt_fill(const SpFillStrokeModel *m,
                        const uint8_t fg[4], const uint8_t bg[4],
                        uint64_t layer_id, char *out, size_t cap)
{
    uint8_t color[4];
    int op;
    int custom_blend;
    SpBuf b;

    if (!m || !out || cap == 0u) return -1;
    switch (m->fill_source) {
    case SP_FILL_FG:
        if (!fg) return -1;
        memcpy(color, fg, 4u);
        break;
    case SP_FILL_BG:
        if (!bg) return -1;
        memcpy(color, bg, 4u);
        break;
    case SP_FILL_GRAY50:
        init_rgba(color, 128, 128, 128, 255);
        break;
    case SP_FILL_WHITE:
        init_rgba(color, 255, 255, 255, 255);
        break;
    case SP_FILL_BLACK:
        init_rgba(color, 0, 0, 0, 255);
        break;
    default:
        return -1;
    }

    op = clamp_i(m->fill_opacity_pct, 1, 100);
    custom_blend = (m->fill_blend[0] != '\0' && strcmp(m->fill_blend, "Normal") != 0);
    if (!custom_blend && !m->preserve_transparency) {
        return sp_wire_fmt_edit_fill(out, cap, layer_id, color, op);
    }

    sb_init(&b, out, cap);
    sb_puts(&b, "{\"cmd\":\"edit.fill\",\"params\":{");
    if (layer_id != 0u) {
        sb_puts(&b, "\"layer_id\":");
        sb_put_u64(&b, layer_id);
        sb_putc(&b, ',');
    }
    sb_puts(&b, "\"color\":");
    sb_put_rgba(&b, color);
    sb_puts(&b, ",\"opacity\":");
    sb_put_fixed(&b, (double)op / 100.0, 2);
    if (custom_blend) {
        sb_puts(&b, ",\"blend_mode\":");
        sb_put_jstr(&b, m->fill_blend);
    }
    if (m->preserve_transparency) {
        sb_puts(&b, ",\"preserve_transparency\":true");
    }
    sb_puts(&b, "}}");
    return sb_finish(&b);
}

int sp_studios_fmt_stroke(const SpFillStrokeModel *m,
                          uint64_t layer_id, char *out, size_t cap)
{
    int w, op;
    if (!m || !out || cap == 0u) return -1;
    if (m->stroke_position < 0 || m->stroke_position > 2) return -1;
    w = clamp_i(m->stroke_width, 1, 250);
    op = clamp_i(m->stroke_opacity_pct, 1, 100);
    return sp_wire_fmt_edit_stroke(out, cap, layer_id, w, m->stroke_rgba,
                                   kStrokePosKeys[m->stroke_position], op);
}
