#ifndef SHEEPPHOTO_STUDIOS_H
#define SHEEPPHOTO_STUDIOS_H

#include "sp_state.h"

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * M9 studio models and Retro68-safe JSON wire encoders for SheepPhoto.
 *
 * Covers six studios matched verbatim to apps/SheepPhoto/engine/src/m6.rs,
 * apps/SheepPhoto/engine/src/engine.rs, and CAPABILITY-MATRIX.md:
 *   1. Layer Styles (all 10 Effect variants: layer.setEffects / layer.clearEffects)
 *   2. Liquify Studio (all 10 LiquifyTool entries: liquify.begin/stroke/commit/cancel)
 *   3. New Document (6 presets, fixed-point px/in/cm conversion: document.new)
 *   4. Image Size (aspect lock, 64-bit safe KiB estimate, engine.rs resample enum: document.resize)
 *   5. Export / Save for Web (stream kinds 4/6/8/10/14 + export meta JSON)
 *   6. Fill / Stroke (edit.fill / edit.stroke with "position")
 *
 * Retro68 PPC32 safety: zero %f/%g/%e/%lld/%llu/%zu in snprintf; all numeric
 * output routes through sp_fmt_u64 / sp_fmt_fixed.
 *
 * Note on Image Size resample enums: engine.rs exec_document_resize accepts
 * "nearest", "bilinear", "bicubic", "bicubicSmoother", "bicubicSharper", and
 * "bicubicAutomatic" (it has no "lanczos" variant).
 */

/* --- Shared constants --- */
#define SP_STUDIOS_MAX_DIM        8192
#define SP_STUDIOS_MIN_DIM        1
#define SP_STUDIOS_FX_STR_MAX     65
#define SP_STUDIOS_FX_MAX_STOPS   4
#define SP_STUDIOS_DOC_NAME_MAX   65

/* --- 1. Layer Styles (10 m6.rs Effect variants) --- */
enum {
    SP_FX_DROP_SHADOW      = 0,
    SP_FX_INNER_SHADOW     = 1,
    SP_FX_OUTER_GLOW       = 2,
    SP_FX_INNER_GLOW       = 3,
    SP_FX_BEVEL_EMBOSS     = 4,
    SP_FX_SATIN            = 5,
    SP_FX_COLOR_OVERLAY    = 6,
    SP_FX_GRADIENT_OVERLAY = 7,
    SP_FX_PATTERN_OVERLAY  = 8,
    SP_FX_STROKE           = 9,
    SP_FX_COUNT            = 10
};

enum {
    SP_GLOW_SRC_EDGE   = 0,
    SP_GLOW_SRC_CENTER = 1
};

enum {
    SP_BEVEL_INNER         = 0,
    SP_BEVEL_OUTER         = 1,
    SP_BEVEL_EMBOSS_STYLE  = 2,
    SP_BEVEL_PILLOW        = 3,
    SP_BEVEL_STROKE_EMBOSS = 4
};

enum {
    SP_BEVEL_TECH_SMOOTH      = 0,
    SP_BEVEL_TECH_CHISEL_HARD = 1,
    SP_BEVEL_TECH_CHISEL_SOFT = 2
};

enum {
    SP_GRAD_STYLE_LINEAR    = 0,
    SP_GRAD_STYLE_RADIAL    = 1,
    SP_GRAD_STYLE_ANGLE     = 2,
    SP_GRAD_STYLE_REFLECTED = 3,
    SP_GRAD_STYLE_DIAMOND   = 4
};

enum {
    SP_STROKE_POS_INSIDE  = 0,
    SP_STROKE_POS_CENTER  = 1,
    SP_STROKE_POS_OUTSIDE = 2
};

typedef struct {
    int     pos_pct;  /* 0..100 -> 0.00..1.00 */
    uint8_t color[4]; /* RGBA8 */
} SpFxGradStop;

typedef struct {
    int     enabled;                    /* 0 or 1 */
    char    blend[SP_BLEND_NAME_MAX];   /* exact engine BlendMode name */
    int     opacity_pct;                /* 0..100 -> 0.00..1.00 */
    uint8_t color[4];                   /* primary color (RGBA8) */
    int     angle;                      /* -360..360 deg */
    int     use_global_light;           /* 0 or 1 (dropShadow/innerShadow) */
    int     distance;                   /* 0..250 px (shadows/satin) */
    int     spread_pct;                 /* 0..100 -> spread/choke 0.00..1.00 */
    int     size;                       /* 0..250 px */
    int     anti_alias;                 /* 0 or 1 (dropShadow/innerShadow) */
    int     noise_pct;                  /* 0..100 -> 0.00..1.00 */
    int     knocks_out;                 /* 0 or 1 (dropShadow) */
    int     range_pct;                  /* 1..100 -> 0.01..1.00 (glows) */
    int     jitter_pct;                 /* 0..100 -> 0.00..1.00 (glows) */
    int     glow_source;                /* SP_GLOW_SRC_* (innerGlow) */
    int     bevel_style;                /* SP_BEVEL_* (bevelEmboss) */
    int     bevel_technique;            /* SP_BEVEL_TECH_* (bevelEmboss) */
    int     depth_pct;                  /* 0..1000 -> 0.00..10.00 (bevelEmboss) */
    int     bevel_up;                   /* 0 or 1 (bevelEmboss) */
    int     soften;                     /* 0..16 px (bevelEmboss) */
    int     altitude;                   /* 0..90 deg (bevelEmboss) */
    uint8_t highlight_color[4];         /* bevelEmboss highlight RGBA8 */
    uint8_t shadow_color[4];            /* bevelEmboss shadow RGBA8 */
    int     invert;                     /* 0 or 1 (satin) */
    int     grad_style;                 /* SP_GRAD_STYLE_* (gradientOverlay) */
    int     grad_scale_pct;             /* 10..1000 -> 0.10..10.00 (gradientOverlay) */
    int     grad_reverse;               /* 0 or 1 (gradientOverlay) */
    int     dither;                     /* 0 or 1 (gradientOverlay) */
    int     stop_count;                 /* 0..SP_STUDIOS_FX_MAX_STOPS */
    SpFxGradStop stops[SP_STUDIOS_FX_MAX_STOPS];
    char    pattern_name[SP_STUDIOS_FX_STR_MAX]; /* patternOverlay name */
    char    pattern_id[SP_STUDIOS_FX_STR_MAX];   /* patternOverlay id */
    int     pattern_scale_pct;          /* 1..1000 -> 0.01..10.00 */
    int     pattern_link;               /* 0 or 1 */
    int     stroke_position;            /* SP_STROKE_POS_* (stroke) */
} SpEffectParams;

typedef struct {
    int            enabled;               /* master Layer Style toggle (0/1) */
    SpEffectParams effects[SP_FX_COUNT];  /* indexed by SP_FX_* */
} SpLayerEffectsModel;

void sp_studios_effects_init(SpLayerEffectsModel *m);
const char *sp_studios_effect_type_key(int fx_idx);
const char *sp_studios_effect_label(int fx_idx);
const char *sp_studios_bevel_style_key(int style);
const char *sp_studios_bevel_tech_key(int tech);
const char *sp_studios_glow_source_key(int src);
const char *sp_studios_grad_style_key(int style);
const char *sp_studios_stroke_pos_key(int pos);
int sp_studios_fmt_set_effects(const SpLayerEffectsModel *m, uint64_t layer_id,
                               char *out, size_t cap);
int sp_studios_fmt_clear_effects(uint64_t layer_id, char *out, size_t cap);

/* --- 2. Liquify Studio (10 LiquifyTool entries) --- */
enum {
    SP_LIQ_FORWARD_WARP = 0,
    SP_LIQ_RECONSTRUCT  = 1,
    SP_LIQ_SMOOTH       = 2,
    SP_LIQ_TWIRL_CW     = 3,
    SP_LIQ_PUCKER       = 4,
    SP_LIQ_BLOAT        = 5,
    SP_LIQ_PUSH_LEFT    = 6,
    SP_LIQ_FREEZE       = 7,
    SP_LIQ_THAW         = 8,
    SP_LIQ_LASSO_MASK   = 9,
    SP_LIQ_TOOL_COUNT   = 10
};

#define SP_LIQ_SIZE_MIN      1
#define SP_LIQ_SIZE_MAX      500

typedef struct {
    int tool;     /* SP_LIQ_* (0..9) */
    int size;     /* 1..500 px */
    int density;  /* 0..100 */
    int pressure; /* 0..100 */
    int rate;     /* 0..100 */
} SpLiquifyModel;

void sp_studios_liquify_init(SpLiquifyModel *m);
const char *sp_studios_liquify_tool_name(int tool);
const char *sp_studios_liquify_tool_key(int tool);
int sp_studios_fmt_liquify_begin(uint64_t layer_id, char *out, size_t cap);
int sp_studios_fmt_liquify_stroke(const SpLiquifyModel *m,
                                  const float (*pts)[2], size_t count,
                                  char *out, size_t cap);
int sp_studios_fmt_liquify_commit(char *out, size_t cap);
int sp_studios_fmt_liquify_cancel(char *out, size_t cap);

/* --- 3. New Document --- */
enum {
    SP_NEWDOC_PRESET_512         = 0,
    SP_NEWDOC_PRESET_640x480     = 1,
    SP_NEWDOC_PRESET_800x600     = 2,
    SP_NEWDOC_PRESET_1024x768    = 3,
    SP_NEWDOC_PRESET_1920x1080   = 4,
    SP_NEWDOC_PRESET_LETTER_300  = 5,
    SP_NEWDOC_PRESET_COUNT       = 6
};

enum {
    SP_UNIT_PX = 0,
    SP_UNIT_IN = 1,
    SP_UNIT_CM = 2
};

enum {
    SP_NEWDOC_BG_WHITE       = 0,
    SP_NEWDOC_BG_BLACK       = 1,
    SP_NEWDOC_BG_TRANSPARENT = 2,
    SP_NEWDOC_BG_BACKGROUND  = 3
};

typedef struct {
    int     preset;                       /* SP_NEWDOC_PRESET_* */
    int32_t width_x100;                   /* fixed-point value * 100 in current unit */
    int32_t height_x100;                  /* fixed-point value * 100 in current unit */
    int     unit;                         /* SP_UNIT_* (px/in/cm) */
    int     dpi;                          /* 72, 150, 300 (clamped 1..2400) */
    int     bg;                           /* SP_NEWDOC_BG_* */
    uint8_t bg_rgba[4];                   /* used when bg == SP_NEWDOC_BG_BACKGROUND */
    char    name[SP_STUDIOS_DOC_NAME_MAX]; /* optional document name */
} SpNewDocModel;

void sp_studios_newdoc_init(SpNewDocModel *m);
int  sp_studios_newdoc_apply_preset(SpNewDocModel *m, int preset_idx);
const char *sp_studios_newdoc_preset_label(int preset_idx);
const char *sp_studios_newdoc_unit_label(int unit);
const char *sp_studios_newdoc_bg_label(int bg);
void sp_studios_newdoc_px_dims(const SpNewDocModel *m, int *out_w, int *out_h);
int  sp_studios_fmt_new_doc(const SpNewDocModel *m, char *out, size_t cap);

/* --- 4. Image Size --- */
enum {
    SP_RESAMPLE_BICUBIC           = 0,
    SP_RESAMPLE_BILINEAR          = 1,
    SP_RESAMPLE_NEAREST           = 2,
    SP_RESAMPLE_BICUBIC_SMOOTHER  = 3,
    SP_RESAMPLE_BICUBIC_SHARPER   = 4,
    SP_RESAMPLE_BICUBIC_AUTOMATIC = 5,
    SP_RESAMPLE_COUNT             = 6
};

typedef struct {
    int orig_w;                /* 1..8192 */
    int orig_h;                /* 1..8192 */
    int new_w;                 /* 1..8192 */
    int new_h;                 /* 1..8192 */
    int constrain_proportions; /* 0 or 1 */
    int resample;              /* SP_RESAMPLE_* */
} SpImageSizeModel;

void sp_imgsize_init(SpImageSizeModel *m, int cur_w, int cur_h);
void sp_imgsize_set_w(SpImageSizeModel *m, int new_w);
void sp_imgsize_set_h(SpImageSizeModel *m, int new_h);
const char *sp_imgsize_resample_key(int resample);
const char *sp_imgsize_resample_label(int resample);
uint64_t sp_imgsize_est_kib(int w, int h);
int sp_studios_fmt_image_size(const SpImageSizeModel *m, char *out, size_t cap);

/* --- 5. Export / Save for Web --- */
enum {
    SP_EXPORT_PNG   = 0,
    SP_EXPORT_JPEG  = 1,
    SP_EXPORT_TIFF  = 2,
    SP_EXPORT_WEBP  = 3,
    SP_EXPORT_PSD   = 4,
    SP_EXPORT_COUNT = 5
};

typedef struct {
    int fmt;       /* SP_EXPORT_* */
    int quality;   /* 1..100 (JPEG, WebP) */
    int lossless;  /* 0 or 1 (WebP) */
    int force_psb; /* 0 or 1 (PSD/PSB) */
} SpExportModel;

void sp_studios_export_init(SpExportModel *m);
uint32_t sp_studios_export_stream_kind(int fmt);
const char *sp_studios_export_ext(int fmt);
const char *sp_studios_export_label(int fmt);
int sp_studios_fmt_export_meta(const SpExportModel *m, char *out, size_t cap);

/* --- 6. Fill / Stroke --- */
enum {
    SP_FILL_FG           = 0,
    SP_FILL_BG           = 1,
    SP_FILL_GRAY50       = 2,
    SP_FILL_WHITE        = 3,
    SP_FILL_BLACK        = 4,
    SP_FILL_SOURCE_COUNT = 5
};

typedef struct {
    int     fill_source;               /* SP_FILL_* */
    int     fill_opacity_pct;          /* 1..100 */
    char    fill_blend[SP_BLEND_NAME_MAX]; /* optional; default "Normal" */
    int     preserve_transparency;     /* 0 or 1 */
    int     stroke_width;              /* 1..250 px */
    int     stroke_position;           /* SP_STROKE_POS_* */
    uint8_t stroke_rgba[4];            /* RGBA8 */
    int     stroke_opacity_pct;        /* 1..100 */
} SpFillStrokeModel;

void sp_studios_fillstroke_init(SpFillStrokeModel *m);
const char *sp_studios_fill_source_label(int src);
const char *sp_studios_fill_source_key(int src);
int sp_studios_fmt_fill(const SpFillStrokeModel *m,
                        const uint8_t fg[4], const uint8_t bg[4],
                        uint64_t layer_id, char *out, size_t cap);
int sp_studios_fmt_stroke(const SpFillStrokeModel *m,
                          uint64_t layer_id, char *out, size_t cap);

#ifdef __cplusplus
}
#endif

#endif /* SHEEPPHOTO_STUDIOS_H */
