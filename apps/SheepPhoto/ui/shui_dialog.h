#ifndef SHUI_DIALOG_H
#define SHUI_DIALOG_H

#include "shui_types.h"

#if !defined(SHUI_HOST_TEST)
#include <Multiverse.h>
#endif

#ifdef __cplusplus
extern "C" {
#endif

/*
 * SheepHybridUI 1.0 declarative modal dialog engine, 2D HSB color picker,
 * sidebar/tabbed section switcher, universal dialog widgets, and generic
 * fixed-point JSON parameter serializer.
 *
 * Pure C11, zero heap allocations, Retro68-safe.
 * Zero %f/%g/%e/%lld/%llu/%zu format specifiers in snprintf.
 *
 * Classic Mac OS 9 PPC32 stack discipline: keep ShuiDialogState and any
 * modal UI containers in static or caller-owned storage, not deep stack locals.
 */

/* Strict height ceiling for 640x480 Classic Mac OS 9 compatibility. */
#define SHUI_DIALOG_MAX_H              380
#define SHUI_DIALOG_MIN_W              220
#define SHUI_DIALOG_MIN_H              140
#define SHUI_DIALOG_MAX_W              620
#define SHUI_DIALOG_MAX_SECTIONS       16u
#define SHUI_DIALOG_FOOTER_H           38
#define SHUI_DIALOG_PAD                12
#define SHUI_DIALOG_SIDEBAR_W          136
#define SHUI_DIALOG_TABS_H             24

#define SHUI_CURVE_MAX_POINTS          16u
#define SHUI_HIST_BINS                 256u
#define SHUI_LIVE_CANVAS_MAX_DIM       240

#define SHUI_CP2D_PART_NONE            0
#define SHUI_CP2D_PART_SV              1
#define SHUI_CP2D_PART_HUE             2

#define SHUI_LC_PHASE_DOWN             0
#define SHUI_LC_PHASE_DRAG             1
#define SHUI_LC_PHASE_UP               2

/* ------------------------------------------------------------------------- */
/* 1. Declarative Modal Layout Geometry (all 4 CONTRACT.md section 2.5 kinds)*/
/* ------------------------------------------------------------------------- */

typedef struct {
    int has_preview;
    int has_reset;
    int show_sidebar_checkboxes;
    int screen_w;
    int screen_h;
    int req_w;
    int req_h;
    int sidebar_w;
    int preview_w;
} ShuiDialogLayoutOpts;

typedef struct {
    ShuiRect window;      /* Global screen rect (w <= 620, h <= 380) */
    ShuiRect sidebar;     /* Non-empty for SHUI_DLG_SIDEBAR */
    ShuiRect tabs;        /* Non-empty for SHUI_DLG_TABS */
    ShuiRect body;        /* Parameter widget area */
    ShuiRect preview;     /* Preview canvas rect (<= 240x240) for STUDIO / opt */
    ShuiRect footer;      /* Bottom control bar */
    ShuiRect preview_chk; /* Footer Preview checkbox */
    ShuiRect reset_btn;   /* Footer Reset button (empty if !has_reset) */
    ShuiRect cancel_btn;  /* Footer Cancel button */
    ShuiRect ok_btn;      /* Footer OK button */
} ShuiDialogLayoutRects;

void shui_dialog_compute_layout(
    ShuiDialogLayout layout,
    const ShuiDialogLayoutOpts *opts,
    ShuiDialogLayoutRects *out);

/* ------------------------------------------------------------------------- */
/* 2. Sidebar / Tabbed Section Switcher                                      */
/* ------------------------------------------------------------------------- */

typedef struct {
    char    label[49]; /* MacRoman display label */
    uint8_t has_checkbox;
    uint8_t enabled;
    uint8_t visible;
} ShuiDialogSectionItem;

typedef struct {
    ShuiDialogLayout      layout;
    ShuiDialogLayoutRects rects;
    ShuiDialogSectionItem sections[SHUI_DIALOG_MAX_SECTIONS];
    int      section_count;
    int      active_section;
    int      preview_enabled;
    int      dirty_preview;
    uint32_t dirty_ticks;
    int      row_height;
    int      checkbox_col_w;
} ShuiDialogState;

void shui_dialog_state_init(
    ShuiDialogState *st,
    ShuiDialogLayout layout,
    const ShuiDialogLayoutOpts *opts);

int shui_dialog_add_section(
    ShuiDialogState *st,
    const char *label_utf8,
    int has_checkbox,
    int enabled);

ShuiRect shui_dialog_sidebar_row_rect(const ShuiDialogState *st, int idx);
ShuiRect shui_dialog_sidebar_checkbox_rect(const ShuiDialogState *st, int idx);
int shui_dialog_sidebar_hit(
    const ShuiDialogState *st,
    int x,
    int y,
    int *out_is_checkbox);

ShuiRect shui_dialog_tab_rect(const ShuiDialogState *st, int idx);
int shui_dialog_tab_hit(const ShuiDialogState *st, int x, int y);

int shui_dialog_set_active_section(ShuiDialogState *st, int idx);
int shui_dialog_toggle_section_enabled(ShuiDialogState *st, int idx);

/* ------------------------------------------------------------------------- */
/* 3. 2D HSB Color Picker Widget                                             */
/* ------------------------------------------------------------------------- */

typedef struct {
    ShuiRect sv_rect;
    ShuiRect hue_rect;
    ShuiRect old_swatch;
    ShuiRect new_swatch;
    int      h_deg;        /* 0..359 */
    int      s_pct;        /* 0..100 */
    int      b_pct;        /* 0..100 */
    uint8_t  orig_rgb[3];
    uint8_t  cur_rgb[3];
    int      dragging_part;
} ShuiColorPicker2D;

void shui_hsb_to_rgb(int h_deg, int s_pct, int b_pct, uint8_t rgb[3]);
void shui_rgb_to_hsb(const uint8_t rgb[3], int *h_deg, int *s_pct, int *b_pct);

void shui_cp2d_init(
    ShuiColorPicker2D *cp,
    ShuiRect sv_rect,
    ShuiRect hue_rect,
    ShuiRect old_swatch,
    ShuiRect new_swatch,
    const uint8_t initial_rgb[3]);

/*
 * Returns 1 if (x, y) is inside the target rect, 0 otherwise.
 * Always writes clamped HSB coordinates when the rect has positive size so
 * continuous drags outside the rect edge remain smoothly clamped.
 */
int shui_cp2d_hit_sv(
    ShuiRect sv_rect,
    int x,
    int y,
    int *out_s_pct,
    int *out_b_pct);

int shui_cp2d_hit_hue(
    ShuiRect hue_rect,
    int x,
    int y,
    int *out_h_deg);

void shui_cp2d_set_sv(ShuiColorPicker2D *cp, int s_pct, int b_pct);
void shui_cp2d_set_hue(ShuiColorPicker2D *cp, int h_deg);
void shui_cp2d_revert(ShuiColorPicker2D *cp);

/* ------------------------------------------------------------------------- */
/* 4. Reusable Universal Dialog Widgets                                      */
/* ------------------------------------------------------------------------- */

/* 4a. anchor_grid (3x3 cell index 0..8) */
ShuiRect shui_anchor_grid_cell_rect(ShuiRect grid_rect, int cell_idx);
int shui_anchor_grid_hit(ShuiRect grid_rect, int x, int y);
int shui_anchor_grid_arrow_vec(
    int active_cell,
    int cell_idx,
    int *out_dx,
    int *out_dy);

/* 4b. curve_spline (<= 16 sorted points, monotonic clamped cubic / linear) */
typedef struct {
    uint8_t x;
    uint8_t y;
} ShuiCurvePoint;

typedef struct {
    ShuiCurvePoint pts[SHUI_CURVE_MAX_POINTS];
    int     count;
    uint8_t linear_mode;
    uint8_t lut[256];
} ShuiCurveSpline;

void shui_curve_init(ShuiCurveSpline *cs);
int shui_curve_add_point(ShuiCurveSpline *cs, int x, int y);
int shui_curve_remove_point(ShuiCurveSpline *cs, int idx);
int shui_curve_move_point(ShuiCurveSpline *cs, int idx, int x, int y);
int shui_curve_hit_point(
    const ShuiCurveSpline *cs,
    ShuiRect box,
    int x,
    int y,
    int tol);
void shui_curve_rebuild_lut(ShuiCurveSpline *cs);
uint8_t shui_curve_eval(const ShuiCurveSpline *cs, int x);

/* 4c. histogram (256-bin normalization + optional tonal stop markers) */
typedef struct {
    int     has_stops;
    uint8_t shadow_pt;
    uint8_t mid_pt;
    uint8_t highlight_pt;
} ShuiHistogramStops;

int shui_histogram_normalize(
    const uint32_t *bins,
    int bin_count,
    int max_bar_h,
    int *out_heights);

/* 4d. live_canvas (bounded <= 240x240 preview rect + pointer drag mapping) */
typedef void (*ShuiLiveCanvasCallback)(
    void *user,
    int norm_x_q1000,
    int norm_y_q1000,
    int doc_x,
    int doc_y,
    int phase);

typedef struct {
    ShuiRect view_rect;
    int      doc_w;
    int      doc_h;
    int      dragging;
    void    *user;
    ShuiLiveCanvasCallback on_pointer;
} ShuiLiveCanvas;

ShuiRect shui_live_canvas_clamp_rect(ShuiRect r);
void shui_live_canvas_init(
    ShuiLiveCanvas *lc,
    ShuiRect rect,
    int doc_w,
    int doc_h);
int shui_live_canvas_map_point(
    const ShuiLiveCanvas *lc,
    int local_x,
    int local_y,
    int *out_norm_x_q1000,
    int *out_norm_y_q1000,
    int *out_doc_x,
    int *out_doc_y);
int shui_live_canvas_pointer_event(
    ShuiLiveCanvas *lc,
    int local_x,
    int local_y,
    int phase);

/* ------------------------------------------------------------------------- */
/* 5. Generic Fixed-Point JSON Parameter Serializer                          */
/* ------------------------------------------------------------------------- */

typedef enum {
    SHUI_PARAM_BOOL = 0,
    SHUI_PARAM_INT,
    SHUI_PARAM_FIXED,
    SHUI_PARAM_COLOR_HEX,
    SHUI_PARAM_STRING
} ShuiParamKind;

typedef struct {
    const char   *key;
    ShuiParamKind kind;
    int32_t       i_val;      /* bool (0/1), int32, or scaled fixed-point */
    uint8_t       fx_digits;  /* decimal digits 1..4 for SHUI_PARAM_FIXED */
    uint8_t       rgb[3];     /* SHUI_PARAM_COLOR_HEX */
    const char   *s_val;      /* SHUI_PARAM_STRING */
} ShuiParamBinding;

/*
 * Serializes typed bindings to a JSON object using integer fixed-point math
 * (zero %f/%g/%e/%lld/%llu/%zu in snprintf).
 * Returns byte length written (excluding NUL), or -1 on invalid input,
 * truncation, or overflow.
 */
int shui_dialog_encode_params_json(
    const ShuiParamBinding *bindings,
    int count,
    char *out_buf,
    size_t out_cap);

/* ------------------------------------------------------------------------- */
/* 6. Classic Mac OS 9 Renderers & Modal Color Picker Runner                 */
/* ------------------------------------------------------------------------- */

#if !defined(SHUI_HOST_TEST)

typedef struct {
    void *user;
    void (*on_update)(void *user, WindowPtr win);
    unsigned (*on_cooperative_idle)(void *user);
    void (*on_preview)(void *user, const uint8_t rgb[3]);
    void (*on_preview_clear)(void *user);
} ShuiColorPickerCallbacks;

void shui_dialog_draw_sections_mac(const ShuiDialogState *st);
void shui_cp2d_draw_mac(const ShuiColorPicker2D *cp);
void shui_anchor_grid_draw_mac(ShuiRect grid_rect, int active_cell);
void shui_curve_draw_mac(
    const ShuiCurveSpline *cs,
    ShuiRect box,
    const uint32_t *opt_hist256);
void shui_histogram_draw_mac(
    ShuiRect box,
    const uint32_t *bins,
    int bin_count,
    const ShuiHistogramStops *stops);
void shui_live_canvas_draw_mac(
    const ShuiLiveCanvas *lc,
    GWorldPtr src_gw,
    int src_w,
    int src_h);

/*
 * Runs a Classic Mac OS 9 modal HSB color picker (<= 380 px tall) with
 * 2D S/B spectrum box, vertical Hue bar, RGB/HSB/Hex readouts, before/after
 * swatch, OK/Cancel, SetPort save/restore, and post-DisposeWindow update drain.
 * Returns 1 if accepted (out_rgb updated), 0 if cancelled.
 */
int shui_color_picker_run_mac(
    const char *title_utf8,
    const uint8_t initial_rgb[3],
    uint8_t out_rgb[3],
    const ShuiColorPickerCallbacks *cb);

#endif /* !SHUI_HOST_TEST */

#ifdef __cplusplus
}
#endif

#endif /* SHUI_DIALOG_H */
