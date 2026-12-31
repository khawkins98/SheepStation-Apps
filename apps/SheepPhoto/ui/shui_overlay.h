#ifndef SHUI_OVERLAY_H
#define SHUI_OVERLAY_H

#include "shui_types.h"

#if !defined(SHUI_HOST_TEST)
#include <Multiverse.h>
#endif

#ifdef __cplusplus
extern "C" {
#endif

/*
 * SheepHybridUI 1.0 OP_OVERLAY (0x0007) parser, generic gesture and shortcut
 * engine, and Classic Mac OS 9 QuickDraw overlay renderer.
 *
 * Pure C11, zero heap allocations, Retro68-safe.
 *
 * IMPORTANT (Classic Mac OS 9 PPC32):
 * ShuiOverlay is ~70 KiB. Callers MUST allocate it with static storage
 * duration or on the heap, never as a stack local.
 */

/* Contract §3.2 caps. */
#define SHUI_OVERLAY_MAX_BYTES         65536u
#define SHUI_OVERLAY_MAX_GUIDES        64u
#define SHUI_OVERLAY_MAX_PATHS         32u
#define SHUI_OVERLAY_MAX_PATH_SEGS     256u
#define SHUI_OVERLAY_MAX_TOTAL_SEGS    1024u
#define SHUI_OVERLAY_MAX_SEL_SEGS      256u
#define SHUI_OVERLAY_MAX_SUBDIV        16u
#define SHUI_OVERLAY_MAX_JSON_DEPTH    16u
#define SHUI_OVERLAY_PATH_ID_MAX       65u

/* Transform box hit-test results. */
#define SHUI_TBOX_HIT_NONE             (-1)
#define SHUI_TBOX_HIT_TL               0
#define SHUI_TBOX_HIT_TC               1
#define SHUI_TBOX_HIT_TR               2
#define SHUI_TBOX_HIT_RC               3
#define SHUI_TBOX_HIT_BR               4
#define SHUI_TBOX_HIT_BC               5
#define SHUI_TBOX_HIT_BL               6
#define SHUI_TBOX_HIT_LC               7
#define SHUI_TBOX_HIT_ROTATE           8
#define SHUI_TBOX_HIT_MOVE             9

/* Transform scale clamp bounds to avoid singular/collapsed matrices. */
#define SHUI_TBOX_MIN_SCALE            0.01
#define SHUI_TBOX_MAX_SCALE            100.0

/* Snap result bit flags. */
#define SHUI_SNAP_NONE                 0x00u
#define SHUI_SNAP_X                    0x01u
#define SHUI_SNAP_Y                    0x02u

/* Spring-loaded key bit flags. */
#define SHUI_SPRING_SPACE              0x01u
#define SHUI_SPRING_OPT                0x02u

/* Polyline vertex buffer cap. */
#define SHUI_POLY_MAX_VERTS            64u

/* Interactive Bezier path editor knot cap. */
#define SHUI_BEZIER_MAX_KNOTS          32u

/* Overlay parser status codes matching CONTRACT.md section 3.2. */
typedef enum {
    SHUI_OVL_OK = 0,
    SHUI_OVL_ERR_NULL,
    SHUI_OVL_ERR_SIZE_CAP,
    SHUI_OVL_ERR_JSON_SYNTAX,
    SHUI_OVL_ERR_NON_FINITE,
    SHUI_OVL_ERR_BAD_VERSION,
    SHUI_OVL_ERR_MALFORMED,
    SHUI_OVL_ERR_ELEMENT_CAP
} ShuiOverlayErr;

typedef enum {
    SHUI_PATH_STYLE_SOLID = 0,
    SHUI_PATH_STYLE_DASHED = 1,
    SHUI_PATH_STYLE_MARCHING = 2
} ShuiPathStyle;

typedef enum {
    SHUI_SEG_MOVE = 0,
    SHUI_SEG_LINE = 1,
    SHUI_SEG_QUAD = 2,
    SHUI_SEG_CUBIC = 3
} ShuiSegKind;

typedef struct {
    double   pos;
    uint32_t color_rgb;
    uint8_t  axis;      /* 'h' or 'v' */
    uint8_t  locked;
    uint8_t  has_color;
} ShuiGuide;

typedef struct {
    double   step_x;
    double   step_y;
    double   offset_x;
    double   offset_y;
    uint32_t color_rgb;
    uint16_t subdivisions; /* 1..16 */
    uint8_t  present;
    uint8_t  enabled;
    uint8_t  has_color;
} ShuiGrid;

typedef struct {
    double  corners[4][2]; /* [0]=TL, [1]=TR, [2]=BR, [3]=BL */
    double  pivot[2];
    double  rotation_deg;
    uint8_t present;
    uint8_t has_pivot;
    uint8_t has_rotation;
    uint8_t show_handles;
} ShuiTransformBox;

typedef struct {
    double  pts[6]; /* move/line: 2, quad: 4, cubic: 6 */
    uint8_t kind;   /* ShuiSegKind */
} ShuiPathSeg;

typedef struct {
    char     id[SHUI_OVERLAY_PATH_ID_MAX];
    uint32_t color_rgb;
    uint16_t seg_start;
    uint16_t seg_count;
    uint8_t  closed;
    uint8_t  style;     /* ShuiPathStyle */
    uint8_t  has_color;
} ShuiPath;

typedef struct {
    double  x;
    double  y;
    double  radius;
    uint8_t present;
    uint8_t active;
    uint8_t has_radius;
    uint8_t aligned;
} ShuiCloneSource;

typedef struct {
    double   x;
    double   y;
    double   w;
    double   h;
    uint8_t  present;
    uint8_t  empty;
    uint16_t seg_count;
    double   segments[SHUI_OVERLAY_MAX_SEL_SEGS][4]; /* [x0, y0, x1, y1] */
} ShuiSelectionBounds;

/*
 * Parsed OP_OVERLAY (0x0007) document.
 * Allocate statically or on heap (not on PPC32 stack).
 */
typedef struct {
    char     version[16];
    uint32_t doc_handle;
    uint32_t doc_rev;
    uint8_t  has_version;
    uint8_t  has_doc_handle;
    uint8_t  has_doc_rev;

    uint16_t guide_count;
    ShuiGuide guides[SHUI_OVERLAY_MAX_GUIDES];

    ShuiGrid grid;
    ShuiTransformBox transform_box;

    uint16_t path_count;
    uint16_t total_seg_count;
    ShuiPath paths[SHUI_OVERLAY_MAX_PATHS];
    ShuiPathSeg segs[SHUI_OVERLAY_MAX_TOTAL_SEGS];

    ShuiCloneSource clone_source;
    ShuiSelectionBounds selection_bounds;
} ShuiOverlay;

/* Interactive transform drag delta relative to the start box pivot. */
typedef struct {
    double dx;
    double dy;
    double sx;
    double sy;
    double angle_deg;
} ShuiTransformDelta;

/* Generic gesture, shortcut, spring-key, and polyline accumulator state. */
typedef struct {
    ShuiGestureMode base_mode;
    ShuiGestureMode active_mode;
    uint8_t  spring_flags;  /* SHUI_SPRING_* */
    uint8_t  dragging;
    uint8_t  snap_enabled;
    uint8_t  opacity_pct;   /* 1..100 */
    int      active_handle; /* SHUI_TBOX_HIT_* */
    double   snap_tol;
    double   start_x;
    double   start_y;
    double   cur_x;
    double   cur_y;
    double   brush_size;    /* generic stroke/tip diameter in doc px */
    double   poly_x[SHUI_POLY_MAX_VERTS];
    double   poly_y[SHUI_POLY_MAX_VERTS];
    uint16_t poly_count;
    uint8_t  poly_closed;
} ShuiGestureState;

/* Viewport transform for overlay rendering in Classic QuickDraw ports. */
typedef struct {
    double   origin_x; /* screen X of document coordinate 0 */
    double   origin_y; /* screen Y of document coordinate 0 */
    double   scale;    /* zoom factor (> 0) */
    ShuiRect clip;     /* viewport rectangle in local port coordinates */
    double   doc_w;    /* document width in doc px (0 if unbounded) */
    double   doc_h;    /* document height in doc px (0 if unbounded) */
} ShuiOverlayView;

/* Error names and strict zero-malloc RFC 8259 OP_OVERLAY parser. */
const char *shui_overlay_err_name(ShuiOverlayErr err);
ShuiOverlayErr shui_overlay_parse(
    ShuiOverlay *out,
    const char *json,
    size_t len);

/* Gesture lifecycle and spring-loaded key overrides. */
void shui_gesture_init(ShuiGestureState *gs, ShuiGestureMode mode);
void shui_gesture_set_mode(ShuiGestureState *gs, ShuiGestureMode mode);
ShuiGestureMode shui_gesture_spring_down(
    ShuiGestureState *gs,
    uint8_t spring_key);
ShuiGestureMode shui_gesture_spring_up(
    ShuiGestureState *gs,
    uint8_t spring_key);

/* Transform box handle geometry, hit-testing, and interactive drag deltas. */
int shui_tbox_handle_point(
    const ShuiTransformBox *tb,
    int handle_idx,
    double *out_x,
    double *out_y);
int shui_tbox_hit_test(
    const ShuiTransformBox *tb,
    double doc_x,
    double doc_y,
    double handle_tol,
    double rotate_ring_tol);
int shui_tbox_drag_update(
    const ShuiTransformBox *start_tb,
    int handle,
    double start_x,
    double start_y,
    double cur_x,
    double cur_y,
    ShuiTransformDelta *out);

/* Guide and grid snapping. */
uint8_t shui_snap_point(
    const ShuiOverlay *ovl,
    double x,
    double y,
    double snap_tol,
    double *out_x,
    double *out_y);

/* Shortcut helpers: '[' / ']' stroke size stepping and '1'..'0' opacity. */
double shui_step_brush_size(
    double current_size,
    int dir,
    double min_size,
    double max_size);
int shui_key_to_opacity(char ch);

/* Polyline vertex accumulation. */
void shui_poly_reset(ShuiGestureState *gs);
int shui_poly_add(ShuiGestureState *gs, double x, double y);
int shui_poly_close(ShuiGestureState *gs);
int shui_poly_hit_close(
    const ShuiGestureState *gs,
    double x,
    double y,
    double tol);

/* Pure-C de Casteljau Bezier evaluators (t in [0, 1]). */
void shui_bezier_quad_eval(
    double x0, double y0,
    double cx, double cy,
    double x1, double y1,
    double t,
    double *out_x, double *out_y);
void shui_bezier_cubic_eval(
    double x0, double y0,
    double c1x, double c1y,
    double c2x, double c2y,
    double x1, double y1,
    double t,
    double *out_x, double *out_y);

/* Interactive Bezier path editor (zero-malloc, Retro68-safe). */
typedef struct {
    float   ax;
    float   ay;
    float   ix;
    float   iy;
    float   ox;
    float   oy;
    uint8_t smooth;
} ShuiBezierKnot;

typedef struct {
    ShuiBezierKnot knots[SHUI_BEZIER_MAX_KNOTS];
    int            count;
    uint8_t        closed;
    int            active_knot; /* -1 when none selected */
} ShuiBezierPath;

void shui_bezier_init(ShuiBezierPath *bp);
void shui_bezier_clear(ShuiBezierPath *bp);
int shui_bezier_add_knot(
    ShuiBezierPath *bp,
    float ax,
    float ay,
    uint8_t smooth);
int shui_bezier_set_handles(
    ShuiBezierPath *bp,
    int idx,
    float ix,
    float iy,
    float ox,
    float oy);
int shui_bezier_hit_knot(
    const ShuiBezierPath *bp,
    float doc_x,
    float doc_y,
    float tol);
int shui_bezier_hit_handle(
    const ShuiBezierPath *bp,
    float doc_x,
    float doc_y,
    float tol,
    int *out_which);
int shui_bezier_move_knot(
    ShuiBezierPath *bp,
    int idx,
    float new_ax,
    float new_ay);
int shui_bezier_move_handle(
    ShuiBezierPath *bp,
    int idx,
    int which,
    float hx,
    float hy);
int shui_bezier_close(ShuiBezierPath *bp);

#if !defined(SHUI_HOST_TEST)
void shui_overlay_draw_mac(
    const ShuiOverlay *ovl,
    const ShuiOverlayView *view,
    const ShuiGestureState *gs);
void shui_bezier_draw_mac(
    const ShuiBezierPath *bp,
    const ShuiOverlayView *view);
#endif

#ifdef __cplusplus
}
#endif

#endif /* SHUI_OVERLAY_H */
