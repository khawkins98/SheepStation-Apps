#ifndef SHEEPPHOTO_M10_H
#define SHEEPPHOTO_M10_H

#include "sp_state.h"

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * M10 vector paths/shapes, adjustment layers, and bounded action macros.
 *
 * Wire commands, JSON keys, enum strings, and numeric bounds are matched
 * verbatim to apps/SheepPhoto/engine/src/m6.rs, engine.rs, and adjust.rs.
 *
 * OP_INSPECT layer "kind" strings emitted by engine.rs::describe_layer and
 * photocraft-doc LayerContent::kind_name():
 *   Raster -> "raster"   (engine.rs overrides kind_name()'s "Pixel")
 *   Group  -> "group"    (engine.rs overrides kind_name()'s "Group")
 *   Adjustment -> "Adjustment"
 *   Fill       -> "Fill"
 *   Text       -> "Type" (photocraft-doc kind_name() emits "Type", not "Text")
 *   Shape      -> "Shape"
 *   Smart      -> "Smart Object"
 *
 * Retro68 PPC32 safety: zero malloc, zero %f/%g/%e/%lld/%llu/%zu in snprintf;
 * all numeric formatting routes through sp_fmt_u64 / sp_fmt_fixed.
 */

/* --- 1. Vector Path & Shape Models --- */
#define SP_M10_MAX_KNOTS      32
#define SP_M10_MAX_COORD      65536.0
#define SP_M10_SHAPE_NAME_MAX 65

enum {
    SP_M10_HANDLE_IN  = 0,
    SP_M10_HANDLE_OUT = 1
};

enum {
    SP_M10_FILL_NONZERO = 0,
    SP_M10_FILL_EVENODD = 1
};

enum {
    SP_M10_STROKE_CENTER  = 0,
    SP_M10_STROKE_INSIDE  = 1,
    SP_M10_STROKE_OUTSIDE = 2
};

typedef struct {
    double ax;
    double ay;
    double ix;
    double iy;
    double ox;
    double oy;
    int    smooth; /* 0 or 1 */
} SpPathKnot;

typedef struct {
    int        knot_count; /* 0..SP_M10_MAX_KNOTS */
    int        closed;     /* 0 or 1 */
    int        fill_rule;  /* SP_M10_FILL_* */
    int        inverted;   /* 0 or 1 */
    SpPathKnot knots[SP_M10_MAX_KNOTS];
} SpPathModel;

typedef struct {
    double  x;
    double  y;
    double  w;
    double  h;
    double  x1;
    double  y1;
    double  x2;
    double  y2;
    double  radius;             /* rect corner radius (0..4096) */
    int     sides;              /* polygon sides (3..100) */
    int     star_ratio_pct;     /* polygon star_ratio * 100 (5..100) */
    double  corner_radius;      /* polygon corner_radius (0..4096) */
    double  weight;             /* line weight (0.1..500) */
    int     has_fill;           /* 0 -> "fill":null, 1 -> "fill":[r,g,b,a] */
    uint8_t fill_rgba[4];       /* RGBA8 */
    int     has_stroke;         /* 0 -> omit stroke, 1 -> stroke object */
    double  stroke_width;       /* 0..500 */
    uint8_t stroke_rgba[4];     /* RGBA8 */
    int     stroke_opacity_pct; /* 0..100 */
    int     stroke_align;       /* SP_M10_STROKE_* */
    int     opacity_pct;        /* 0..100 (layer opacity) */
    char    name[SP_M10_SHAPE_NAME_MAX]; /* optional layer name */
} SpShapeSpec;

void sp_m10_path_init(SpPathModel *m);
int  sp_m10_path_add_knot(SpPathModel *m, double ax, double ay);
int  sp_m10_path_set_handles(SpPathModel *m, int idx,
                             double ix, double iy,
                             double ox, double oy, int smooth);
/* Returns knot index [0..knot_count-1] within radius, or -1 on miss/error. */
int  sp_m10_path_hit_knot(const SpPathModel *m, double x, double y, double radius);
/* Checks extended handles (handles differing from anchor). Returns 1 on hit, 0 on miss. */
int  sp_m10_path_hit_handle(const SpPathModel *m, double x, double y, double radius,
                            int *out_knot_idx, int *out_which);
int  sp_m10_path_move_knot(SpPathModel *m, int idx, double ax, double ay);
int  sp_m10_path_move_handle(SpPathModel *m, int idx, int which, double hx, double hy);
int  sp_m10_path_close(SpPathModel *m, int closed);
void sp_m10_path_clear(SpPathModel *m);

void sp_m10_shape_init(SpShapeSpec *s);

/* Path & shape wire encoders (return byte length written, or -1 on error/truncation). */
int sp_m10_fmt_path_set(const SpPathModel *m, char *out, size_t cap);
int sp_m10_fmt_path_to_selection(const char *mode, char *out, size_t cap);
int sp_m10_fmt_path_fill_stroke(int has_fill, const uint8_t fill_rgba[4],
                                int has_stroke, const uint8_t stroke_rgba[4],
                                double stroke_width, int opacity_pct,
                                uint64_t layer_id, char *out, size_t cap);
int sp_m10_fmt_shape_rect(const SpShapeSpec *s, char *out, size_t cap);
int sp_m10_fmt_shape_ellipse(const SpShapeSpec *s, char *out, size_t cap);
int sp_m10_fmt_shape_polygon(const SpShapeSpec *s, char *out, size_t cap);
int sp_m10_fmt_shape_line(const SpShapeSpec *s, char *out, size_t cap);

/* --- 2. Adjustment Layer Models & Encoders --- */
/* Indices 0..7 match Layer > New Adjustment Layer in sp_menus.c;
 * indices 8..14 cover the remaining m6.rs layer.addAdjustment kinds. */
typedef enum {
    SP_ADJ_LEVELS              = 0,
    SP_ADJ_CURVES              = 1,
    SP_ADJ_HUE_SATURATION      = 2,
    SP_ADJ_COLOR_BALANCE       = 3,
    SP_ADJ_BRIGHTNESS_CONTRAST = 4,
    SP_ADJ_INVERT              = 5,
    SP_ADJ_POSTERIZE           = 6,
    SP_ADJ_THRESHOLD           = 7,
    SP_ADJ_EXPOSURE            = 8,
    SP_ADJ_VIBRANCE            = 9,
    SP_ADJ_BLACK_WHITE         = 10,
    SP_ADJ_PHOTO_FILTER        = 11,
    SP_ADJ_CHANNEL_MIXER       = 12,
    SP_ADJ_GRADIENT_MAP        = 13,
    SP_ADJ_SELECTIVE_COLOR     = 14,
    SP_ADJ_COUNT               = 15
} SpAdjLayerKind;

const char *sp_m10_adj_kind_key(SpAdjLayerKind kind);
const char *sp_m10_adj_kind_label(SpAdjLayerKind kind);
const char *sp_m10_adj_default_params(SpAdjLayerKind kind);
int sp_m10_fmt_add_adjustment(SpAdjLayerKind kind, const char *params_json,
                              char *out, size_t cap);
int sp_m10_fmt_edit_adjustment(uint64_t layer_id, SpAdjLayerKind kind,
                               const char *params_json, char *out, size_t cap);

/* --- 3. Actions Macro Model & Encoders --- */
#define SP_M10_MAX_ACTION_STEPS  64
#define SP_M10_ACTION_CMD_MAX    64
#define SP_M10_ACTION_PARAMS_MAX 256
#define SP_M10_ACTION_LABEL_MAX  64

typedef struct {
    char cmd[SP_M10_ACTION_CMD_MAX];
    char params_json[SP_M10_ACTION_PARAMS_MAX];
    char label[SP_M10_ACTION_LABEL_MAX];
} SpActionStep;

typedef struct {
    int          recording;      /* 0 or 1 */
    int          selected;       /* selected step index, or -1 */
    int          step_count;     /* 0..SP_M10_MAX_ACTION_STEPS */
    int          reported_count; /* count reported by engine reply */
    int          truncated;      /* 1 if reply truncated or params/step exceeded bounds */
    SpActionStep steps[SP_M10_MAX_ACTION_STEPS];
} SpActionsModel;

void sp_m10_actions_init(SpActionsModel *m);
int  sp_m10_actions_parse_reply(SpActionsModel *m, const char *json, size_t len);
int  sp_m10_actions_delete_step(SpActionsModel *m, int idx);
void sp_m10_actions_clear(SpActionsModel *m);

int sp_m10_fmt_action_record_start(int append, char *out, size_t cap);
int sp_m10_fmt_action_record_stop(char *out, size_t cap);
int sp_m10_fmt_action_list(char *out, size_t cap);
/* Strictly rejects nested action.* commands, document.new, and step_count > 64. */
int sp_m10_fmt_action_play(const SpActionsModel *m, char *out, size_t cap);

#ifdef __cplusplus
}
#endif

#endif /* SHEEPPHOTO_M10_H */
