#ifndef SHEEPPHOTO_STATE_H
#define SHEEPPHOTO_STATE_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Pure C11 document, layer, tool, palette, undo/redo, modal idle pause,
 * local clipped ink preview, and 0.4-ready engine wire protocol adapter
 * for SheepPhoto.
 *
 * Op codes match apps/SheepPhoto/engine/src/engine.rs verbatim where defined.
 * Proposed WP 3B/0.4 extensions are explicitly marked below.
 */

/* Private SheepPhoto op codes carried over generic ABI sh_dispatch. */
#define SP_OP_CAPS                  0x0001u /* engine.rs: OP_CAPS */
#define SP_OP_SCHEMA                0x0002u /* engine.rs: OP_SCHEMA */
#define SP_OP_EXEC                  0x0003u /* engine.rs: OP_EXEC */
#define SP_OP_SELECTION_OUTLINE     0x0004u /* engine.rs: OP_SELECTION_OUTLINE */
#define SP_OP_DOC_CLOSE             0x0005u /* engine.rs: OP_DOC_CLOSE */
#define SP_OP_THUMBNAIL             0x0006u /* engine.rs: OP_THUMBNAIL */
#define SP_OP_OVERLAY               0x0007u /* engine.rs: OP_OVERLAY */
#define SP_OP_UI_MANIFEST           0x0008u /* engine.rs: OP_UI_MANIFEST */
#define SP_OP_OPEN_PCRAFT           0x0010u /* engine.rs: OP_OPEN_PCRAFT */
#define SP_OP_INSPECT               0x0011u /* engine.rs: OP_INSPECT */
#define SP_OP_STREAM_OPEN_BEGIN     0x0012u /* engine.rs: OP_STREAM_OPEN_BEGIN */
#define SP_OP_STREAM_OPEN_CHUNK     0x0013u /* engine.rs: OP_STREAM_OPEN_CHUNK */
#define SP_OP_STREAM_OPEN_COMMIT    0x0014u /* engine.rs: OP_STREAM_OPEN_COMMIT */
#define SP_OP_SET_LAYER_OPACITY     0x0020u /* engine.rs: OP_SET_LAYER_OPACITY */
#define SP_OP_APPLY_STROKE          0x0021u /* engine.rs: OP_APPLY_STROKE */
#define SP_OP_SET_LAYER_VISIBLE     0x0022u /* engine.rs: OP_SET_LAYER_VISIBLE */
#define SP_OP_UNDO                  0x0030u /* engine.rs: OP_UNDO */
#define SP_OP_REDO                  0x0031u /* engine.rs: OP_REDO */
#define SP_OP_SAVE_BEGIN            0x0040u /* engine.rs: OP_SAVE_BEGIN */
#define SP_OP_SAVE_READ             0x0041u /* engine.rs: OP_SAVE_READ */
#define SP_OP_SAVE_END              0x0042u /* engine.rs: OP_SAVE_END */
#define SP_OP_SAVE_ONESHOT          0x0043u /* engine.rs: OP_SAVE_ONESHOT */

/* M1 ABI 1.0 stream kinds (matches engine.rs verbatim). */
#define SP_STREAM_KIND_OPEN_PCRAFT  1u
#define SP_STREAM_KIND_SAVE_PCRAFT  2u
#define SP_STREAM_KIND_OPEN_PNG     3u
#define SP_STREAM_KIND_EXPORT_PNG   4u
#define SP_STREAM_KIND_OPEN_JPEG    5u
#define SP_STREAM_KIND_EXPORT_JPEG  6u
#define SP_STREAM_KIND_OPEN_TIFF    7u
#define SP_STREAM_KIND_EXPORT_TIFF  8u
#define SP_STREAM_KIND_OPEN_WEBP    9u
#define SP_STREAM_KIND_EXPORT_WEBP  10u
#define SP_STREAM_KIND_OPEN_GIF     11u
#define SP_STREAM_KIND_OPEN_BMP     12u
#define SP_STREAM_KIND_OPEN_PSD     13u
#define SP_STREAM_KIND_EXPORT_PSD   14u

/* Bounded classic guest limits (inside 16 MiB SIZE partition). */
#define SP_MAX_LAYERS               16u
#define SP_MAX_UNDO_DEPTH           32u
#define SP_MAX_HISTORY              32u
#define SP_HISTORY_LABEL_MAX        40u
#define SP_BLEND_NAME_MAX           24u
#define SP_LAYER_NAME_MAX           48u
#define SP_DOC_NAME_MAX             64u
#define SP_STATUS_MAX               128u
#define SP_MAX_SEL_SEGMENTS         128u
#define SP_BRUSH_MIN                1
#define SP_BRUSH_MAX                200
#define SP_BRUSH_DEFAULT            8
#define SP_INK_MAX_W                512
#define SP_INK_MAX_H                384
#define SP_MAX_POLY_LASSO_PTS       64u

typedef enum {
    SP_TOOL_MOVE            = 0,
    SP_TOOL_BRUSH           = 1,
    SP_TOOL_ERASER          = 2,
    SP_TOOL_MARQUEE_RECT    = 3,
    SP_TOOL_MARQUEE_ELLIPSE = 4,
    SP_TOOL_LASSO           = 5,
    SP_TOOL_MAGIC_WAND      = 6,
    SP_TOOL_CROP            = 7,
    SP_TOOL_BUCKET          = 8,
    SP_TOOL_GRADIENT        = 9,
    SP_TOOL_EYEDROPPER      = 10,
    SP_TOOL_TYPE            = 11,
    SP_TOOL_HAND            = 12,
    SP_TOOL_ZOOM            = 13,
    SP_TOOL_COUNT           = 14, /* Tier A count preserved for backward compatibility. */
    /* M7 Tier B tools (appended after 0..13; do not renumber existing values). */
    SP_TOOL_PENCIL          = 14,
    SP_TOOL_CLONE_STAMP     = 15,
    SP_TOOL_SPOT_HEALING    = 16,
    SP_TOOL_HEALING         = 17,
    SP_TOOL_DODGE           = 18,
    SP_TOOL_BURN            = 19,
    SP_TOOL_SPONGE          = 20,
    SP_TOOL_BLUR_BRUSH      = 21,
    SP_TOOL_SHARPEN_BRUSH   = 22,
    SP_TOOL_SMUDGE          = 23,
    SP_TOOL_BG_ERASER       = 24,
    SP_TOOL_MAGIC_ERASER    = 25,
    SP_TOOL_COLOR_REPLACE   = 26,
    SP_TOOL_POLYGON_LASSO   = 27,
    SP_TOOL_QUICK_SELECT    = 28,
    SP_TOOL_PEN             = 29,
    SP_TOOL_PATH_SELECT     = 30,
    SP_TOOL_SHAPE_RECT      = 31,
    SP_TOOL_SHAPE_ELLIPSE   = 32,
    SP_TOOL_SHAPE_POLYGON   = 33,
    SP_TOOL_SHAPE_LINE      = 34,
    SP_TOOL_ALL_COUNT       = 35
} SpTool;

/* Toolbox flyout group IDs (18 slots grouping Tier A + Tier B tools). */
typedef enum {
    SP_TGROUP_MOVE          = 0,
    SP_TGROUP_MARQUEE       = 1,
    SP_TGROUP_LASSO         = 2,
    SP_TGROUP_SELECT        = 3,
    SP_TGROUP_CROP          = 4,
    SP_TGROUP_EYEDROPPER    = 5,
    SP_TGROUP_HEALING       = 6,
    SP_TGROUP_BRUSH         = 7,
    SP_TGROUP_STAMP         = 8,
    SP_TGROUP_ERASER        = 9,
    SP_TGROUP_FILL          = 10,
    SP_TGROUP_BLUR          = 11,
    SP_TGROUP_TONE          = 12,
    SP_TGROUP_PEN           = 13,
    SP_TGROUP_TYPE          = 14,
    SP_TGROUP_SHAPE         = 15,
    SP_TGROUP_HAND          = 16,
    SP_TGROUP_ZOOM          = 17,
    SP_TGROUP_COUNT         = 18
} SpToolGroup;

/* Right-dock tabbed palette groups (5 groups matching upstream PhotoCraft). */
typedef enum {
    SP_DOCK_COLOR           = 0, /* Color / Swatches */
    SP_DOCK_PROPS           = 1, /* Properties / Adjustments / Brushes */
    SP_DOCK_LAYERS          = 2, /* Layers / Channels / Paths */
    SP_DOCK_HISTORY         = 3, /* History / Actions */
    SP_DOCK_NAV             = 4, /* Navigator / Info / Histogram */
    SP_DOCK_COUNT           = 5
} SpDockGroup;

/* Bounded Classic thumbnail cache limits (strictly inside <= 6 MiB GWorld cap). */
#define SP_GWORLD_BUDGET_BYTES      (6u * 1024u * 1024u)
#define SP_THUMB_LAYER_MAX_DIM      32u
#define SP_THUMB_LAYER_MAX_SLOTS    16u
#define SP_THUMB_MINIMAP_MAX_DIM    64u
#define SP_THUMB_BPP                4u

/* Shared command IDs across menus, keyboard shortcuts, and palettes. */
typedef enum {
    SP_CMD_OPEN             = 1,
    SP_CMD_SAVE_COPY        = 2,
    SP_CMD_RECOVER          = 3,
    SP_CMD_CANCEL           = 4,
    SP_CMD_ZOOM_IN          = 5,
    SP_CMD_ZOOM_OUT         = 6,
    SP_CMD_ZOOM_FIT         = 7,
    SP_CMD_ZOOM_ACTUAL      = 8,
    SP_CMD_DIVIDER          = 9,
    SP_CMD_UNDO             = 10,
    SP_CMD_REDO             = 11,
    SP_CMD_TOOL_MOVE        = 12,
    SP_CMD_TOOL_BRUSH       = 13,
    SP_CMD_TOOL_ERASER      = 14,
    SP_CMD_BRUSH_SMALLER    = 15,
    SP_CMD_BRUSH_LARGER     = 16,
    SP_CMD_LAYER_TOGGLE_VIS = 17,
    SP_CMD_LAYER_NEXT       = 18,
    SP_CMD_LAYER_PREV       = 19,
    SP_CMD_OPACITY_DEC10    = 20,
    SP_CMD_OPACITY_INC10    = 21,
    SP_CMD_OPACITY_DEC1     = 22,
    SP_CMD_OPACITY_INC1     = 23,
    SP_CMD_OPACITY_73       = 24,
    SP_CMD_OPACITY_100      = 25,
    SP_CMD_NEW_SAMPLE       = 26,
    SP_CMD_RECONNECT        = 27,
    SP_CMD_SELECT_LAYER_1   = 31,
    SP_CMD_SELECT_LAYER_9   = 39,
    /* M2 Classic Workspace extensions */
    SP_CMD_NEW_DOC          = 40,
    SP_CMD_EXPORT_PNG       = 41,
    SP_CMD_EXPORT_JPEG      = 42,
    SP_CMD_EXPORT_TIFF      = 43,
    SP_CMD_EXPORT_WEBP      = 44,
    SP_CMD_EXPORT_PSD       = 45,
    SP_CMD_CLOSE_DOC        = 46,
    SP_CMD_EXPORT_STUDIO    = 47,
    SP_CMD_DOC_RESIZE       = 50,
    SP_CMD_DOC_CANVAS_SIZE  = 51,
    SP_CMD_DOC_CROP         = 52,
    SP_CMD_DOC_ROTATE_90CW  = 53,
    SP_CMD_DOC_ROTATE_90CCW = 54,
    SP_CMD_DOC_ROTATE_180   = 55,
    SP_CMD_DOC_FLIP_H       = 56,
    SP_CMD_DOC_FLIP_V       = 57,
    SP_CMD_DOC_HISTOGRAM    = 58,
    SP_CMD_LAYER_NEW        = 60,
    SP_CMD_LAYER_NEW_GROUP  = 61,
    SP_CMD_LAYER_DUPLICATE  = 62,
    SP_CMD_LAYER_DELETE     = 63,
    SP_CMD_LAYER_RENAME     = 64,
    SP_CMD_LAYER_MOVE_UP    = 65,
    SP_CMD_LAYER_MOVE_DOWN  = 66,
    SP_CMD_LAYER_MERGE_DOWN = 67,
    SP_CMD_LAYER_FLATTEN    = 68,
    SP_CMD_LAYER_MASK_ADD   = 69,
    SP_CMD_LAYER_MASK_SEL   = 70,
    SP_CMD_LAYER_MASK_TOGGLE= 71,
    SP_CMD_LAYER_MASK_INVERT= 72,
    SP_CMD_LAYER_MASK_DELETE= 73,
    SP_CMD_LAYER_EDIT_TEXT  = 74,
    SP_CMD_SELECT_ALL       = 80,
    SP_CMD_SELECT_NONE      = 81,
    SP_CMD_SELECT_INVERT    = 82,
    SP_CMD_SELECT_FEATHER   = 83,
    SP_CMD_SELECT_EXPAND    = 84,
    SP_CMD_SELECT_CONTRACT  = 85,
    SP_CMD_TOOL_MARQUEE_RECT= 90,
    SP_CMD_TOOL_MARQUEE_ELL = 91,
    SP_CMD_TOOL_LASSO       = 92,
    SP_CMD_TOOL_MAGIC_WAND  = 93,
    SP_CMD_TOOL_CROP        = 94,
    SP_CMD_TOOL_BUCKET      = 95,
    SP_CMD_TOOL_GRADIENT    = 96,
    SP_CMD_TOOL_EYEDROPPER  = 97,
    SP_CMD_TOOL_TYPE        = 98,
    SP_CMD_TOOL_HAND        = 99,
    SP_CMD_TOOL_ZOOM        = 100,
    SP_CMD_SWAP_COLORS      = 101,
    SP_CMD_RESET_COLORS     = 102,
    SP_CMD_LAST_FILTER      = 103,
    SP_CMD_PREVIEW_CLEAR    = 104,
    SP_CMD_PREVIEW_TOGGLE   = 105,
    SP_CMD_OPACITY_10       = 106,
    SP_CMD_OPACITY_25       = 107,
    SP_CMD_OPACITY_50       = 108,
    SP_CMD_OPACITY_75       = 109,
    SP_CMD_FILTER_GALLERY   = 110, /* Slice 5D hook: Filter > Filter Gallery... */
    SP_CMD_VIEW_RULERS      = 111, /* View > Rulers (Cmd-R) */
    SP_CMD_OPACITY_20       = 112,
    SP_CMD_OPACITY_30       = 113,
    SP_CMD_OPACITY_40       = 114,
    SP_CMD_OPACITY_60       = 115,
    SP_CMD_OPACITY_70       = 116,
    SP_CMD_OPACITY_80       = 117,
    SP_CMD_OPACITY_90       = 118,
    SP_CMD_FILTER_LIQUIFY   = 119,
    SP_CMD_WIN_TOOLS        = 120,
    SP_CMD_WIN_OPTIONS      = 121,
    SP_CMD_WIN_LAYERS       = 122,
    SP_CMD_WIN_HISTORY      = 123,
    SP_CMD_WIN_RESET_LAYOUT = 124,
    SP_CMD_WIN_COLOR        = 125,
    SP_CMD_WIN_INFO         = 126,
    SP_CMD_ABOUT            = 127,
    SP_CMD_ZOOM_PRESET_BASE = 130, /* 25,33,50,67,100,150,200,300,400,800 */
    SP_CMD_SELECT_LAYER_BASE= 150, /* 150..165 for layers 0..15 */
    SP_CMD_WIN_DOC_BASE     = 180, /* 180..183 for open document slots 0..3 */
    SP_CMD_BLEND_MODE_BASE  = 200, /* 200..233 for 34 upstream BlendModes */
    /* M7 10-menu & Tier B command IDs (appended; existing values untouched). */
    SP_CMD_EDIT_CUT             = 240,
    SP_CMD_EDIT_COPY            = 241,
    SP_CMD_EDIT_COPY_MERGED     = 242,
    SP_CMD_EDIT_PASTE           = 243,
    SP_CMD_EDIT_CLEAR           = 244,
    SP_CMD_EDIT_FILL            = 245,
    SP_CMD_EDIT_STROKE          = 246,
    SP_CMD_EDIT_FREE_TRANSFORM  = 247,
    SP_CMD_LAYER_STYLES         = 250,
    SP_CMD_LAYER_RASTERIZE      = 251,
    SP_CMD_LAYER_ADJ_LEVELS     = 252,
    SP_CMD_LAYER_ADJ_CURVES     = 253,
    SP_CMD_LAYER_ADJ_HUESAT     = 254,
    SP_CMD_LAYER_ADJ_COLORBAL   = 255,
    SP_CMD_LAYER_ADJ_BRIGHTCON  = 256,
    SP_CMD_LAYER_ADJ_INVERT     = 257,
    SP_CMD_LAYER_ADJ_POSTERIZE  = 258,
    SP_CMD_LAYER_ADJ_THRESHOLD  = 259,
    SP_CMD_TYPE_NEW_LAYER       = 260,
    SP_CMD_TYPE_EDIT_LAYER      = 261,
    SP_CMD_TYPE_SIZE_INC        = 262,
    SP_CMD_TYPE_SIZE_DEC        = 263,
    SP_CMD_TYPE_SIZE_12         = 264,
    SP_CMD_TYPE_SIZE_18         = 265,
    SP_CMD_TYPE_SIZE_24         = 266,
    SP_CMD_TYPE_SIZE_36         = 267,
    SP_CMD_TYPE_SIZE_48         = 268,
    SP_CMD_TYPE_SIZE_72         = 269,
    SP_CMD_TYPE_WEIGHT_400      = 270,
    SP_CMD_TYPE_WEIGHT_500      = 271,
    SP_CMD_TYPE_WEIGHT_600      = 272,
    SP_CMD_TYPE_WEIGHT_700      = 273,
    SP_CMD_TYPE_ALIGN_LEFT      = 274,
    SP_CMD_TYPE_ALIGN_CENTER    = 275,
    SP_CMD_TYPE_ALIGN_RIGHT     = 276,
    SP_CMD_TYPE_RASTERIZE       = 277,
    SP_CMD_VIEW_GUIDE_NEW       = 280,
    SP_CMD_VIEW_GUIDE_CLEAR     = 281,
    SP_CMD_VIEW_GUIDES          = 282,
    SP_CMD_VIEW_GRID            = 283,
    SP_CMD_VIEW_SNAP            = 284,
    SP_CMD_VIEW_TASK_BAR        = 285,
    SP_CMD_VIEW_DOC_TABS        = 286,
    SP_CMD_WIN_DOCK_COLOR       = 290,
    SP_CMD_WIN_DOCK_PROPS       = 291,
    SP_CMD_WIN_DOCK_LAYERS      = 292,
    SP_CMD_WIN_DOCK_HISTORY     = 293,
    SP_CMD_WIN_DOCK_NAV         = 294,
    SP_CMD_WIN_TASK_BAR         = 295,
    SP_CMD_HELP_SHORTCUTS       = 300,
    SP_CMD_HELP_CAPABILITIES    = 301,
    SP_CMD_TOOL_PENCIL          = 310,
    SP_CMD_TOOL_CLONE_STAMP     = 311,
    SP_CMD_TOOL_SPOT_HEALING    = 312,
    SP_CMD_TOOL_HEALING         = 313,
    SP_CMD_TOOL_DODGE           = 314,
    SP_CMD_TOOL_BURN            = 315,
    SP_CMD_TOOL_SPONGE          = 316,
    SP_CMD_TOOL_BLUR_BRUSH      = 317,
    SP_CMD_TOOL_SHARPEN_BRUSH   = 318,
    SP_CMD_TOOL_SMUDGE          = 319,
    SP_CMD_TOOL_BG_ERASER       = 320,
    SP_CMD_TOOL_MAGIC_ERASER    = 321,
    SP_CMD_TOOL_COLOR_REPLACE   = 322,
    SP_CMD_TOOL_POLYGON_LASSO   = 323,
    SP_CMD_TOOL_QUICK_SELECT    = 324,
    SP_CMD_TOOL_PEN             = 325,
    SP_CMD_TOOL_PATH_SELECT     = 326,
    SP_CMD_TOOL_SHAPE_RECT      = 327,
    SP_CMD_TOOL_SHAPE_ELLIPSE   = 328,
    SP_CMD_TOOL_SHAPE_POLYGON   = 329,
    SP_CMD_TOOL_SHAPE_LINE      = 330,
    SP_CMD_PATH_FILL            = 331,
    SP_CMD_PATH_STROKE          = 332,
    SP_CMD_PATH_TO_SELECTION    = 333,
    SP_CMD_PATH_CLEAR           = 334,
    SP_CMD_LAYER_EDIT_ADJ       = 335,
    SP_CMD_ACTION_REC           = 336,
    SP_CMD_ACTION_STOP          = 337,
    SP_CMD_ACTION_PLAY          = 338,
    SP_CMD_ACTION_DEL           = 339,
    SP_CMD_ACTION_CLEAR         = 340,
    SP_CMD_SCHEMA_BASE      = 1000 /* 1000 + schema catalog index */
} SpCommandId;

typedef enum {
    SP_PEND_NONE        = 0,
    SP_PEND_OPEN_STREAM = 1,
    SP_PEND_SAVE_STREAM = 2,
    SP_PEND_SUBMIT      = 3,
    SP_PEND_TILE_RENDER = 4
} SpPendingOp;

typedef struct {
    uint64_t id;
    char     name[SP_LAYER_NAME_MAX];
    char     blend_mode[SP_BLEND_NAME_MAX];
    uint8_t  opacity_pct;      /* 0..100, exact integer percentage (supports 73%). */
    uint8_t  fill_opacity_pct; /* 0..100. */
    uint8_t  visible;          /* 0 or 1. */
    uint8_t  is_group;         /* 0 or 1. */
    uint8_t  is_text;          /* 0 or 1 (kind == "text" or "Type"). */
    uint8_t  is_adjustment;    /* 0 or 1 (kind == "Adjustment"). */
    uint8_t  is_shape;         /* 0 or 1 (kind == "Shape"). */
    uint8_t  has_mask;         /* 0 or 1. */
    uint8_t  mask_enabled;     /* 0 or 1. */
    uint8_t  depth;            /* Group nesting depth for UI indentation. */
} SpLayer;

typedef struct {
    uint32_t index;
    char     label[SP_HISTORY_LABEL_MAX];
    uint8_t  active;
} SpHistoryItem;

typedef struct {
    int32_t x0, y0, x1, y1;
} SpSelSegment;

typedef struct {
    int has_selection;
    int32_t bounds[4];
    int truncated;
    uint32_t seg_count;
    SpSelSegment segs[SP_MAX_SEL_SEGMENTS];
} SpSelOutline;

typedef struct {
    int x0, y0, x1, y1; /* Half-open [x0, x1) x [y0, y1). */
} SpRect;

/* Single-bit local ink preview buffer (clipped, zero heap traffic). */
typedef struct {
    uint8_t bits[SP_INK_MAX_H][SP_INK_MAX_W / 8];
    int width;
    int height;
    SpRect clip;
    uint32_t rev; /* doc_rev this preview belongs to. */
    int has_ink;
} SpInkDraft;

typedef struct {
    SpLayer layers[SP_MAX_LAYERS];
    uint32_t layer_count;
    uint32_t selected_layer;
} SpLayerSnapshot;

/* Pure state/budget metadata for bounded layer thumbnails and doc minimap. */
typedef struct {
    uint64_t layer_id;
    uint32_t doc_rev;
    uint16_t width;
    uint16_t height;
    uint8_t  valid;
    uint8_t  dirty;
} SpLayerThumbMeta;

typedef struct {
    SpLayerThumbMeta layers[SP_THUMB_LAYER_MAX_SLOTS];
    uint32_t doc_minimap_rev;
    uint16_t minimap_w;
    uint16_t minimap_h;
    uint8_t  minimap_valid;
    uint8_t  minimap_dirty;
    uint32_t thumb_bytes;   /* Reserved bytes for layer thumbs + minimap. */
    uint32_t doc_gw_bytes;  /* Bytes allocated by document canvas GWorlds. */
    uint32_t budget_bytes;  /* Total GWorld cap (<= SP_GWORLD_BUDGET_BYTES). */
} SpThumbCacheMeta;

typedef struct {
    int doc_x, doc_y, doc_w, doc_h;
    int canvas_x, canvas_y, canvas_w, canvas_h;
    int status_y, status_h;
    int layers_x, layers_y, layers_w, layers_h, layers_default_vis;
    int tools_x, tools_y, tools_w, tools_h, tools_default_vis;
    int options_x, options_y, options_w, options_h, options_default_vis;
    int history_x, history_y, history_w, history_h, history_default_vis;
    int color_x, color_y, color_w, color_h, color_default_vis;
    int info_x, info_y, info_w, info_h, info_default_vis;
    /* M7 chrome: doc tab strip, contextual task bar, and 5 right-dock slots. */
    int doc_tab_x, doc_tab_y, doc_tab_w, doc_tab_h, doc_tab_default_vis;
    int task_bar_x, task_bar_y, task_bar_w, task_bar_h, task_bar_default_vis;
    int dock_x[SP_DOCK_COUNT], dock_y[SP_DOCK_COUNT];
    int dock_w[SP_DOCK_COUNT], dock_h[SP_DOCK_COUNT];
    int dock_default_vis[SP_DOCK_COUNT];
} SpLayout;

typedef struct {
    int doc_loaded;
    char doc_name[SP_DOC_NAME_MAX];
    uint32_t doc_w;
    uint32_t doc_h;
    uint32_t doc_rev;
    uint32_t last_saved_copy_rev;
    int has_saved_copy;
    int dirty;

    SpLayer layers[SP_MAX_LAYERS];
    uint32_t layer_count;
    uint32_t selected_layer;

    SpLayerSnapshot undo_stack[SP_MAX_UNDO_DEPTH];
    uint32_t undo_depth;
    SpLayerSnapshot redo_stack[SP_MAX_UNDO_DEPTH];
    uint32_t redo_depth;

    SpTool active_tool;
    int brush_size;
    int brush_hardness; /* 0..100 */
    int brush_opacity;  /* 0..100 */
    int brush_flow;     /* 0..100 */
    int wand_tolerance; /* 0..255 */
    int wand_contiguous;
    int marquee_feather;    /* 0..100 px */
    int marquee_anti_alias; /* 0 or 1 */
    int gradient_shape;     /* 0=linear, 1=radial, 2=angle, 3=reflected, 4=diamond */
    int gradient_reverse;   /* 0 or 1 */
    int gradient_opacity;   /* 1..100 */
    int type_size;          /* 8..200 px */
    int type_weight;        /* 400, 500, 600, 700 */
    int type_align;         /* 0=Left, 1=Center, 2=Right */
    int move_last_dx;
    int move_last_dy;
    int crop_live_active;
    int crop_live_w;
    int crop_live_h;
    int cursor_doc_x;
    int cursor_doc_y;
    int has_cursor;
    int sel_bounds_w;
    int sel_bounds_h;
    char color_mode[16];
    int rulers_visible;
    uint8_t brush_rgba[4];
    uint8_t fg_rgba[4];
    uint8_t bg_rgba[4];
    uint8_t sample_rgba[4];
    int has_sample;

    int zoom_pct; /* 25, 33, 50, 67, 100, 150, 200, 300, 400, 800 */
    int pan_x;
    int pan_y;
    uint32_t viewport_gen;
    uint32_t view_scale_num;
    uint32_t view_scale_den;
    int has_selection;
    int has_preview;
    int preview_enabled;

    SpHistoryItem history[SP_MAX_HISTORY];
    uint32_t history_len;
    uint32_t history_index;

    int layers_palette_open;
    int tools_palette_open;
    int options_palette_open;
    int history_palette_open;
    int color_palette_open;
    int info_palette_open;

    int modal_depth;
    int in_modal; /* Mirrors (modal_depth > 0); pauses idle engine polling. */
    int closing;

    SpPendingOp pending_op;
    uint32_t pending_req_id;
    uint32_t pending_rev;
    uint64_t pending_done;
    uint64_t pending_total;
    int cancel_requested;

    uint32_t last_engine_op;
    SpInkDraft ink;
    char status[SP_STATUS_MAX];
    /* M7 status notice stickiness (prevents idle "Ready" from clobbering guards). */
    uint32_t status_sticky_ticks;
    /* M7 Navigator/Info freshness tracking after resize/canvas size/crop/inspect. */
    uint32_t info_gen;
    int info_dirty;
    /* M7 right-dock 5 tabbed groups & workspace visibility toggles. */
    uint8_t dock_active_tab[SP_DOCK_COUNT];
    uint8_t dock_group_open[SP_DOCK_COUNT];
    int doc_tabs_visible;
    int task_bar_visible;
    int guides_visible;
    int grid_visible;
    int snap_enabled;
    uint32_t guide_count;
    /* M7 inline layer rename & drag-to-reorder state. */
    int rename_active;
    int rename_layer_idx;
    char rename_buf[SP_LAYER_NAME_MAX];
    int drag_src_layer;
    int drag_target_idx;
    /* M7 bounded thumbnail cache budget metadata. */
    SpThumbCacheMeta thumbs;
    /* M8 Free Transform fixed-point state (no floats required on Retro68). */
    int transform_active;
    int tx_sx_pct;          /* 100 = 1.00x */
    int tx_sy_pct;          /* 100 = 1.00x */
    int tx_angle_tenth_deg; /* -155 = -15.5 deg */
    int tx_dx;
    int tx_dy;
    int tx_flip_h;
    int tx_flip_v;
    /* M8 Clone Stamp / Healing source state. */
    int clone_src_set;
    int clone_src_x;
    int clone_src_y;
    int clone_aligned;
    /* M8 Retouch tool options. */
    int retouch_strength;   /* 1..100 */
    int retouch_range;      /* 0=shadows, 1=midtones, 2=highlights */
    int sponge_mode;        /* 0=desaturate, 1=saturate */
    /* M8 Grid configuration. */
    int grid_step;          /* default 32 */
    int grid_subdiv;        /* default 4 */
    /* M8 Polygon lasso point accumulator (bounded <= SP_MAX_POLY_LASSO_PTS). */
    int32_t  poly_pts[SP_MAX_POLY_LASSO_PTS][2];
    uint32_t poly_pt_count;
} SpAppState;

/* Unified M8 retouch/paint stroke options matching apps/SheepPhoto/engine/src/m6.rs. */
typedef struct {
    uint64_t layer_id;      /* Omit from JSON when 0. */
    int      brush_size;    /* 1..500 px */
    int      hardness_pct;  /* 0..100 */
    int      opacity_pct;   /* 0..100 */
    int      flow_pct;      /* 0..100 */
    int      strength_pct;  /* 0..100: exposure (dodge/burn) or strength (blur/sharpen/smudge). */
    int      range;         /* 0=shadows, 1=midtones, 2=highlights (dodge/burn). */
    int      sponge_mode;   /* 0=desaturate, 1=saturate (sponge). */
    int      has_source;    /* 1 to emit source_x/source_y (required for cloneStamp, optional for heal). */
    int      source_x;
    int      source_y;
    int      aligned;       /* 0 or 1 (cloneStamp). */
    int      tolerance_pct; /* 0..100 -> 0.00..1.00 (bgErase, colorReplace). */
    int      contiguous;    /* 0 or 1 (limits: contiguous/discontiguous). */
    int      protect_fg;    /* 0 or 1 (bgErase protect_foreground). */
    int      anti_alias;    /* 0 or 1 (colorReplace). */
    uint8_t  color[4];      /* pencil, colorReplace, smudge finger_paint. */
    uint8_t  fg_rgba[4];    /* bgErase foreground. */
    uint8_t  bg_rgba[4];    /* bgErase / colorReplace background. */
} SpPaintStrokeOpts;

/* Parsed OP_CAPS reply fields (zero heap). */
typedef struct {
    char photocraft_version[24];
    char engine_variant[16];
    char engine_build[48];
    uint32_t abi_version;
    uint32_t stream_chunk_bytes;
    uint32_t max_tile_dim;
} SpCapsInfo;

/* Parsed OP_OPEN_PCRAFT / stream_commit / OP_INSPECT reply fields (zero heap). */
typedef struct {
    uint32_t handle;
    uint32_t revision;
    uint32_t width;
    uint32_t height;
    uint32_t layer_count;
    uint32_t icc_bytes;
    int has_icc;
    uint32_t undo_depth;
    uint32_t redo_depth;
    uint32_t warning_count; /* unsupported_features + lossy_save_risks */
    uint64_t active_layer_id;
    int has_active_layer_id;
    int has_selection;
    int has_preview;
    uint32_t view_scale_num;
    uint32_t view_scale_den;
    uint32_t history_index;
    uint32_t history_len;
    uint32_t parsed_history;
    SpHistoryItem history[SP_MAX_HISTORY];
    SpLayer layers[SP_MAX_LAYERS];
    uint32_t parsed_layers;
} SpInspectInfo;

/* Parsed OP_SET_LAYER_OPACITY / OP_SET_LAYER_VISIBLE / OP_APPLY_STROKE / UNDO / REDO reply. */
typedef struct {
    uint32_t revision;
    uint32_t undo_depth;
    uint32_t redo_depth;
    int has_dirty_rect;
    int32_t dirty_rect[4];
} SpEditReplyInfo;

/* Initialization & demo/reference document seeding. */
void sp_state_init(SpAppState *st);
void sp_state_load_demo_doc(SpAppState *st, const char *name,
                            uint32_t w, uint32_t h);
void sp_state_set_status(SpAppState *st, const char *msg);
void sp_state_set_status_notice(SpAppState *st, const char *msg, uint32_t sticky_ticks);
void sp_state_set_idle_status(SpAppState *st, const char *msg);
void sp_state_tick_status(SpAppState *st, uint32_t elapsed_ticks);

/* Document geometry updates that keep Navigator & Info synchronized immediately. */
void sp_state_set_doc_dims(SpAppState *st, uint32_t new_w, uint32_t new_h);
int  sp_state_apply_doc_resize(SpAppState *st, uint32_t new_w, uint32_t new_h);
int  sp_state_apply_canvas_size(SpAppState *st, uint32_t new_w, uint32_t new_h);
int  sp_state_apply_crop(SpAppState *st, uint32_t new_w, uint32_t new_h);
void sp_state_clear_info_dirty(SpAppState *st);

/* M7 flyout tool group helpers. */
SpToolGroup sp_tool_group_id(SpTool tool);
SpTool      sp_tool_group_first(SpToolGroup group);
uint32_t    sp_tool_group_member_count(SpToolGroup group);
SpTool      sp_tool_group_member(SpToolGroup group, uint32_t index);
SpTool      sp_tool_cycle_group(SpTool current);
const char *sp_tool_group_name(SpToolGroup group);

/* M7 right-dock 5 tabbed group helpers. */
uint32_t    sp_dock_tab_count(SpDockGroup group);
const char *sp_dock_group_title(SpDockGroup group);
const char *sp_dock_tab_label(SpDockGroup group, uint32_t tab_idx);
int         sp_state_set_dock_tab(SpAppState *st, SpDockGroup group, uint32_t tab_idx);
int         sp_state_toggle_dock_group(SpAppState *st, SpDockGroup group);

/* M7 inline layer rename & drag-to-reorder state helpers. */
int  sp_state_begin_layer_rename(SpAppState *st, uint32_t layer_index);
int  sp_state_commit_layer_rename(SpAppState *st, const char *new_name);
void sp_state_cancel_layer_rename(SpAppState *st);
int  sp_state_begin_layer_drag(SpAppState *st, uint32_t src_layer_index);
int  sp_state_update_layer_drag(SpAppState *st, int target_idx);
int  sp_state_commit_layer_drag(SpAppState *st);
void sp_state_cancel_layer_drag(SpAppState *st);

/* M7 bounded thumbnail cache metadata & GWorld budget math (<= 6 MiB total). */
uint32_t sp_thumb_bytes_for_dims(uint32_t w, uint32_t h);
void     sp_thumb_cache_init(SpThumbCacheMeta *tc, uint32_t doc_gw_bytes);
void     sp_thumb_cache_invalidate_all(SpThumbCacheMeta *tc);
int      sp_thumb_cache_set_layer(SpThumbCacheMeta *tc, uint32_t slot,
                                  uint64_t layer_id, uint32_t doc_rev,
                                  uint32_t w, uint32_t h);
int      sp_thumb_cache_set_minimap(SpThumbCacheMeta *tc, uint32_t doc_rev,
                                    uint32_t w, uint32_t h);
uint32_t sp_thumb_cache_total_bytes(const SpThumbCacheMeta *tc);
int      sp_thumb_cache_within_budget(const SpThumbCacheMeta *tc);

/* Modal dialog idle pause guard (menus, Nav dialogs, alerts). */
void sp_state_modal_enter(SpAppState *st);
void sp_state_modal_exit(SpAppState *st);
int sp_state_should_poll_idle(const SpAppState *st);

/* Zero-palette-dependency command availability & dispatch. */
int sp_state_command_enabled(const SpAppState *st, int cmd_id);
int sp_state_dispatch(SpAppState *st, int cmd_id);
int sp_state_set_layer_opacity(SpAppState *st, uint32_t layer_index, int pct);
int sp_state_set_layer_visible(SpAppState *st, uint32_t layer_index, int visible);
int sp_state_set_zoom(SpAppState *st, int zoom_pct);
int sp_state_set_pan(SpAppState *st, int pan_x, int pan_y);
int sp_state_commit_stroke(SpAppState *st);

/* Save Copy keeps source dirty and never clobbers doc_rev if doc moved ahead. */
void sp_state_note_save_copy_done(SpAppState *st, uint32_t saved_rev);

/* Engine pending operation & cancellation state. */
void sp_state_begin_pending(SpAppState *st, SpPendingOp op,
                            uint32_t req_id, uint32_t doc_rev,
                            uint64_t total_bytes);
void sp_state_update_progress(SpAppState *st, uint64_t done_bytes,
                              uint64_t total_bytes);
uint32_t sp_state_request_cancel(SpAppState *st);
/* Returns 1 if reply was applied, 0 if ignored as stale/mismatched. */
int sp_state_finish_pending(SpAppState *st, uint32_t req_id,
                            uint32_t reply_rev, int ok);

/* Clipped local 1-bit ink preview buffer. */
void sp_ink_reset(SpInkDraft *d, int width, int height, SpRect clip, uint32_t rev);
void sp_ink_dab(SpInkDraft *d, int cx, int cy, int diameter);
void sp_ink_segment(SpInkDraft *d, int x0, int y0, int x1, int y1, int diameter);
int sp_ink_get(const SpInkDraft *d, int x, int y);
int sp_ink_clear_if_rev_matches(SpInkDraft *d, uint32_t committed_rev);

/* Responsive layout for 640x480 and 800x600+ (avoids menu bar & Control Strip). */
void sp_state_compute_layout(int screen_w, int screen_h, SpLayout *out);

/* Decimal wire formatters for JSON payloads. */
size_t sp_fmt_u64(char buf[24], uint64_t v);
int sp_fmt_fixed(char buf[24], double v, int decimals);

/* Multi-segment stroke collector with bounded adaptive downsampling. */
#define SP_STROKE_COLLECT_MAX 256u

typedef struct {
    float  pts[SP_STROKE_COLLECT_MAX][3];
    size_t count;
    int    last_x;
    int    last_y;
    int    tail_x;
    int    tail_y;
    int    has_tail;
    int    min_step;
} SpStrokeCollector;

void sp_stroke_collector_init(SpStrokeCollector *sc, int start_x, int start_y);
void sp_stroke_collector_push(SpStrokeCollector *sc, int x, int y);
void sp_stroke_collector_finish(SpStrokeCollector *sc);

/* Minimal 0.4/0.3/1.0 engine JSON & binary wire formatters (zero heap). */
int sp_wire_fmt_set_opacity(char *out, size_t cap, uint64_t layer_id, int pct);
int sp_wire_fmt_set_visible(char *out, size_t cap, uint64_t layer_id, int visible);
int sp_wire_fmt_apply_stroke(char *out, size_t cap, uint64_t layer_id,
                             const uint8_t rgba[4], int brush_size,
                             const float (*pts)[3], size_t point_count);
int sp_wire_fmt_live_paint_stroke(char *out, size_t cap,
                                  const char *coalesce_key,
                                  uint64_t layer_id,
                                  const uint8_t rgba[4],
                                  int brush_size,
                                  int hardness_pct,
                                  int opacity_pct,
                                  int flow_pct,
                                  int eraser,
                                  const float (*pts)[3],
                                  size_t point_count);
void sp_wire_fmt_save_read(uint8_t out[8], uint32_t offset, uint32_t len);

/* Minimal zero-heap JSON reply parsers matching apps/SheepPhoto/engine/src/engine.rs. */
int sp_wire_parse_caps(const char *json, size_t len, SpCapsInfo *out);
int sp_wire_parse_inspect(const char *json, size_t len, SpInspectInfo *out);
int sp_wire_parse_edit_reply(const char *json, size_t len, SpEditReplyInfo *out);
int sp_wire_parse_selection_outline(const char *json, size_t len, SpSelOutline *out);

/* Apply parsed engine inspect snapshot into UI state without clearing dirty on edit replies. */
void sp_state_apply_inspect(SpAppState *st, const SpInspectInfo *info, const char *doc_name);
void sp_state_apply_inspect_ex(SpAppState *st, const SpInspectInfo *info,
                               const char *doc_name, int preserve_dirty);

/* Convert UTF-8 punctuation (ellipsis, smart quotes, dashes, degree, NBSP) to MacRoman. */
size_t sp_utf8_to_macroman(const char *in, char *out, size_t cap);

/* Strip known image/document extensions before appending -copy.pcraft or export suffixes. */
void sp_strip_doc_ext(const char *name, char *out, size_t cap);

/* Swizzle straight RGBA8 pixels to QuickDraw big-endian 32-bit ARGB [0xFF,R,G,B]
   compositing semi-transparent pixels over a subtle checkerboard backdrop. */
void sp_rgba8_to_qd_argb(const uint8_t *src_rgba, uint8_t *dst_argb,
                         uint32_t width, uint32_t height,
                         size_t dst_stride, uint32_t origin_x, uint32_t origin_y);

/* Human-readable helpers & stream-kind mapping for Open/Import/Export. */
const char *sp_tool_name(SpTool tool);
uint32_t sp_stream_kind_for_filename(const char *name);
uint32_t sp_stream_kind_for_hfs_type(uint32_t ftype);

/* Synchronize the broker's per-handle dispatch revision from SH_EVT_JOB_REPLY.d2.
 * hybrid_broker.cpp bumps doc_revs[doc_handle] on EVERY Dispatch (including
 * OP_INSPECT, preview.set/clear, document.histogram, and OP_SELECTION_OUTLINE)
 * while rejecting future submits whose expected_rev != doc_revs[doc_handle].
 * For document.new (req_handle == 0), the broker bumped handle 0, so the new
 * document handle starts at broker rev 0. */
void sp_sync_broker_rev(uint32_t *io_broker_rev, uint32_t req_handle, uint32_t reply_d2);

/* Compute the sibling-relative destination index for layer.reorder.
 * Returns 1 if a move is possible within the selected layer's parent group,
 * writing the target sibling index to *out_to_index; returns 0 at a boundary. */
int sp_layer_sibling_reorder_target(const SpAppState *st, int move_up, uint32_t *out_to_index);

/* Return 1 if an OP_EXEC command mutates document/layer/selection/history state
 * and should chain OP_INSPECT if the engine reply lacks full InspectResp fields. */
int sp_exec_cmd_needs_inspect(const char *cmd_id);
int sp_exec_json_needs_inspect(const char *json, size_t len);

/* Return 1 if a brush/eraser stroke may be committed without drifting local rev. */
int sp_layer_is_non_raster(const SpLayer *ly);
int sp_state_can_submit_stroke(const SpAppState *st, int is_engine_doc, int engine_ready);

/* M5 workspace wire formatters & parsers matching apps/SheepPhoto/engine/src/engine.rs. */
const char *sp_gradient_shape_name(int shape_idx);
int sp_wire_fmt_gradient_for_layer(char *out, size_t cap, uint64_t layer_id,
                                   int fx, int fy, int tx, int ty,
                                   const uint8_t start_rgba[4], const uint8_t end_rgba[4],
                                   int shape, int reverse, int opacity_pct);
int sp_wire_fmt_gradient(char *out, size_t cap, int fx, int fy, int tx, int ty,
                         const uint8_t start_rgba[4], const uint8_t end_rgba[4],
                         int shape, int reverse, int opacity_pct);
int sp_wire_fmt_paint_fill_for_layer(char *out, size_t cap, int x, int y,
                                     const uint8_t rgba[4], int tolerance,
                                     int contiguous, int opacity_pct,
                                     uint64_t layer_id);
int sp_wire_fmt_paint_fill(char *out, size_t cap, int x, int y,
                           const uint8_t rgba[4], int tolerance,
                           int contiguous, int opacity_pct);
int sp_wire_fmt_layer_translate(char *out, size_t cap, int dx, int dy, uint64_t layer_id);
int sp_wire_fmt_color_sample(char *out, size_t cap, int x, int y);
int sp_wire_parse_color_sample(const char *json, size_t len,
                               uint8_t out_rgba[4], int *out_x, int *out_y);

/* Pure-C11 single-key Photoshop shortcut mapping (returns 0 when ignored). */
int sp_state_map_shortcut_key(const SpAppState *st, int ch,
                              int cmd_held, int textedit_active);

/* M8 state helpers (Free Transform reset, polygon lasso accumulator, retouch names). */
void     sp_state_reset_transform(SpAppState *st);
void     sp_state_poly_reset(SpAppState *st);
int      sp_state_poly_add(SpAppState *st, int x, int y);
uint32_t sp_state_poly_count(const SpAppState *st);
const char *sp_retouch_range_name(int range);
const char *sp_sponge_mode_name(int mode);
void     sp_paint_stroke_opts_from_state(const SpAppState *st, uint64_t layer_id,
                                         SpPaintStrokeOpts *out);

/* M8 Retro68-safe JSON wire encoders matching apps/SheepPhoto/engine/src/m6.rs verbatim. */
/* Free Transform (5) */
int sp_wire_fmt_transform_begin(char *out, size_t cap, uint64_t layer_id);
int sp_wire_fmt_transform_preview(char *out, size_t cap,
                                  double sx, double sy,
                                  double angle_deg, double skew_x, double skew_y,
                                  double dx, double dy, int flip_h, int flip_v);
int sp_wire_fmt_transform_commit(char *out, size_t cap);
int sp_wire_fmt_transform_cancel(char *out, size_t cap);
int sp_wire_fmt_transform_apply(char *out, size_t cap, uint64_t layer_id,
                                double sx, double sy,
                                double angle_deg, double skew_x, double skew_y,
                                double dx, double dy, int flip_h, int flip_v);

/* Edit (2): edit.stroke uses m6.rs key "position" ("inside"|"center"|"outside"). */
int sp_wire_fmt_edit_fill(char *out, size_t cap, uint64_t layer_id,
                          const uint8_t rgba[4], int opacity_pct);
int sp_wire_fmt_edit_stroke(char *out, size_t cap, uint64_t layer_id,
                            int width, const uint8_t rgba[4],
                            const char *position, int opacity_pct);

/* Retouch & Paint Tools (13): 12 stroke tools via unified encoder + magicErase click tool. */
int sp_wire_fmt_paint_tool_stroke(char *out, size_t cap, const char *cmd,
                                  const SpPaintStrokeOpts *opts,
                                  const float (*pts)[3], size_t point_count);
int sp_wire_fmt_paint_magic_erase(char *out, size_t cap, uint64_t layer_id,
                                  int x, int y, int tolerance,
                                  int contiguous, int anti_alias, int opacity_pct);

/* Selection (3) */
int sp_wire_fmt_select_single_row(char *out, size_t cap, int y, const char *mode);
int sp_wire_fmt_select_single_col(char *out, size_t cap, int x, const char *mode);
int sp_wire_fmt_select_quick(char *out, size_t cap, int size, const char *mode,
                             const float (*pts)[2], size_t point_count);

/* Compute clamped viewport dirty rect for a brush stroke chunk (1 if non-empty). */
int sp_stroke_dirty_view_rect(const float (*pts)[3], size_t point_count,
                              int brush_size,
                              int scroll_x, int scroll_y, int zoom_pct,
                              int canvas_w, int canvas_h,
                              int *out_x0, int *out_y0,
                              int *out_x1, int *out_y1);

/* Guides & Grid (4) */
int sp_wire_fmt_guide_add(char *out, size_t cap, const char *axis, double pos);
int sp_wire_fmt_guide_remove(char *out, size_t cap, const char *axis,
                             int index, double pos);
int sp_wire_fmt_guide_clear(char *out, size_t cap);
int sp_wire_fmt_grid_set(char *out, size_t cap, int enabled,
                         double step_x, double step_y, int subdivisions);

#ifdef __cplusplus
}
#endif

#endif /* SHEEPPHOTO_STATE_H */
