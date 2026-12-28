#ifndef SHUI_TYPES_H
#define SHUI_TYPES_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * SheepHybridUI 1.0 core data types and manifest/wire helpers.
 * Pure C11, zero heap allocations, Retro68-safe.
 *
 * IMPORTANT (Classic Mac OS 9 PPC32):
 * ShuiManifest is large (~250-350 KiB). Callers MUST allocate it with
 * static storage duration or on the heap, never as a stack local.
 */

/* Contract constants (CONTRACT.md sections 1-4). */
#define SHUI_VERSION_STR               "1.0"
#define SHUI_MENU_MAX_ITEMS            31u
#define SHUI_MENU_MAX_TOTAL            64u
#define SHUI_MENU_MAX_TOPLEVEL         12u
#define SHUI_MENU_ID_APPLE             128
#define SHUI_MENU_ID_MIN               129
#define SHUI_MENU_ID_MAX               899
#define SHUI_POPUP_ID_MIN              900
#define SHUI_POPUP_ID_MAX              999
#define SHUI_POPUP_FLYOUT_ID           950
#define SHUI_QUIT_CMD                  32767u

#define SHUI_DEFAULT_OP_CAPS           0x0001u
#define SHUI_DEFAULT_OP_EXEC           0x0003u
#define SHUI_DEFAULT_OP_DOC_CLOSE      0x0005u
#define SHUI_DEFAULT_OP_THUMBNAIL      0x0006u
#define SHUI_DEFAULT_OP_OVERLAY        0x0007u
#define SHUI_DEFAULT_OP_UI_MANIFEST    0x0008u
#define SHUI_DEFAULT_OP_INSPECT        0x0011u

#define SHUI_THUMB_HDR_BYTES           8u
#define SHUI_THUMB_MAX_DIM             64u
#define SHUI_THUMB_MAX_TOTAL_BYTES     (SHUI_THUMB_HDR_BYTES + SHUI_THUMB_MAX_DIM * SHUI_THUMB_MAX_DIM * 4u)
#define SHUI_THUMB_FLAG_HAS_ALPHA      0x0001u
#define SHUI_THUMB_FLAG_CHECKERBOARD   0x0002u
#define SHUI_THUMB_FLAGS_RESERVED_MASK 0xFFFCu

#define SHUI_BITMASK_MAX_WORDS         64u
#define SHUI_BITMASK_MAX_BITS          4096u
#define SHUI_BITMASK_MAX_HEX_DIGITS    512u

#define SHUI_TREE_MAX_ITEMS            64u
#define SHUI_TREE_MAX_DEPTH            8u
#define SHUI_TREE_THUMB_MAX_DIM        32u

#define SHUI_DOC_TABS_MAX_SLOTS        16u
#define SHUI_DOC_TABS_STRIP_MAX        4u

/* Static pool caps for ShuiManifest. */
#define SHUI_MAX_MENU_ITEMS_TOTAL      512u
#define SHUI_MAX_TOOL_GROUPS           24u
#define SHUI_MAX_TOOLS_PER_GROUP       12u
#define SHUI_MAX_TOOLS_TOTAL           96u
#define SHUI_MAX_TOOL_OPTIONS          12u
#define SHUI_MAX_DOCK_PANELS           16u
#define SHUI_MAX_PANEL_WIDGETS         64u
#define SHUI_MAX_DIALOGS               64u
#define SHUI_MAX_DIALOG_PARAMS         64u
#define SHUI_MAX_DIALOG_SECTIONS       64u
#define SHUI_MAX_SECTION_WIDGET_REFS   256u
#define SHUI_MAX_WIDGETS_TOTAL         320u
#define SHUI_MAX_POPUP_OPTIONS         256u
#define SHUI_MAX_ROW_BUTTONS           128u
#define SHUI_MAX_TASKBAR_GROUPS        32u
#define SHUI_MAX_TASKBAR_ITEMS_PER_GRP 10u
#define SHUI_MAX_TASKBAR_ITEMS_TOTAL   128u
#define SHUI_MAX_TASKBAR_CUSTOM        32u

/* Error codes returned by parsers and validators. */
typedef enum {
    SHUI_OK = 0,
    SHUI_ERR_NULL,
    SHUI_ERR_JSON_SYNTAX,
    SHUI_ERR_JSON_NON_FINITE,
    SHUI_ERR_MISSING_VERSION,
    SHUI_ERR_UNSUPPORTED_VERSION,
    SHUI_ERR_MANIFEST_INVALID,
    SHUI_ERR_MENU_OVERFLOW,
    SHUI_ERR_MENU_COUNT_OVERFLOW,
    SHUI_ERR_MENU_ID_INVALID,
    SHUI_ERR_MENU_ID_RESERVED,
    SHUI_ERR_MENU_ID_COLLISION,
    SHUI_ERR_MENU_ID_DUPLICATE,
    SHUI_ERR_MENU_ID_EXHAUSTED,
    SHUI_ERR_UNKNOWN_WIDGET,
    SHUI_ERR_WIDGET_INVALID,
    SHUI_ERR_POPUP_ID_INVALID,
    SHUI_ERR_POPUP_ID_COLLISION,
    SHUI_ERR_TOOLBAR_INVALID,
    SHUI_ERR_PANEL_INVALID,
    SHUI_ERR_DIALOG_INVALID,
    SHUI_ERR_TASKBAR_INVALID,
    SHUI_ERR_DOCTABS_INVALID,
    SHUI_ERR_DUPLICATE_ID,
    SHUI_ERR_CAPACITY,
    SHUI_ERR_CAPS_INVALID,
    SHUI_ERR_UNKNOWN_UI_OP,
    SHUI_ERR_INVALID_UI_OP,
    SHUI_ERR_THUMB_MALFORMED,
    SHUI_ERR_THUMB_BAD_DIM,
    SHUI_ERR_THUMB_BAD_FLAGS,
    SHUI_ERR_THUMB_BAD_RESERVED,
    SHUI_ERR_THUMB_SIZE_MISMATCH,
    SHUI_ERR_BITMASK_INVALID,
    SHUI_ERR_NOT_FOUND
} ShuiErr;

/* Platform-neutral integer rectangle. */
typedef struct {
    int16_t x;
    int16_t y;
    int16_t w;
    int16_t h;
} ShuiRect;

/* Resolved OP_CAPS.ui_ops slot map. */
typedef struct {
    uint16_t ui_manifest;
    uint16_t exec;
    uint16_t inspect;
    uint16_t doc_close;
    uint16_t thumbnail;
    uint16_t overlay;
} ShuiUiOps;

/* Arbitrary-length bitmask up to 4096 bits (word 0 holds bits 0..63). */
typedef struct {
    uint64_t words[SHUI_BITMASK_MAX_WORDS];
    uint16_t word_count;
} ShuiBitmask;

/* Decoded OP_THUMBNAIL 8-byte little-endian header. */
typedef struct {
    uint16_t w;
    uint16_t h;
    uint16_t flags;
    uint16_t reserved;
    uint8_t  has_alpha;
    uint8_t  checkerboard_applied;
    uint32_t payload_bytes;
    uint32_t total_bytes;
} ShuiThumbHdr;

/* Menu item kinds. */
typedef enum {
    SHUI_MENU_KIND_ITEM = 0,
    SHUI_MENU_KIND_SEPARATOR = 1,
    SHUI_MENU_KIND_SUBMENU = 2,
    SHUI_MENU_KIND_HEADER = 3
} ShuiMenuKind;

/* Shortcut modifier flags. */
#define SHUI_MOD_SHIFT 0x01u
#define SHUI_MOD_OPT   0x02u
#define SHUI_MOD_CTRL  0x04u

/* Tool gesture modes. */
typedef enum {
    SHUI_GESTURE_POINT = 0,
    SHUI_GESTURE_DRAG_RECT,
    SHUI_GESTURE_DRAG_LINE,
    SHUI_GESTURE_POLYLINE,
    SHUI_GESTURE_BEZIER,
    SHUI_GESTURE_TRANSFORM_BOX,
    SHUI_GESTURE_PAN,
    SHUI_GESTURE_ZOOM,
    SHUI_GESTURE_NONE
} ShuiGestureMode;

/* Tool cursor kinds. */
typedef enum {
    SHUI_CURSOR_ARROW = 0,
    SHUI_CURSOR_CROSSHAIR,
    SHUI_CURSOR_HAND,
    SHUI_CURSOR_GRAB,
    SHUI_CURSOR_ZOOM_IN,
    SHUI_CURSOR_ZOOM_OUT,
    SHUI_CURSOR_IBEAM,
    SHUI_CURSOR_MOVE,
    SHUI_CURSOR_DROPPER,
    SHUI_CURSOR_RESIZE_NS,
    SHUI_CURSOR_RESIZE_EW,
    SHUI_CURSOR_RESIZE_NWSE,
    SHUI_CURSOR_RESIZE_NESW
} ShuiCursorKind;

/* The 18 universal widget primitives. */
typedef enum {
    SHUI_WIDGET_SLIDER = 0,
    SHUI_WIDGET_NUMBER,
    SHUI_WIDGET_CHECKBOX,
    SHUI_WIDGET_POPUP,
    SHUI_WIDGET_BUTTON,
    SHUI_WIDGET_BUTTON_ROW,
    SHUI_WIDGET_LABEL,
    SHUI_WIDGET_DIVIDER,
    SHUI_WIDGET_SWATCH_GRID,
    SHUI_WIDGET_COLOR_PICKER_2D,
    SHUI_WIDGET_TREE_LIST,
    SHUI_WIDGET_HISTORY_LIST,
    SHUI_WIDGET_ACTION_LIST,
    SHUI_WIDGET_MINIMAP,
    SHUI_WIDGET_HISTOGRAM,
    SHUI_WIDGET_CURVE_SPLINE,
    SHUI_WIDGET_ANCHOR_GRID,
    SHUI_WIDGET_LIVE_CANVAS
} ShuiWidgetType;

/* Widget bit flags stored in ShuiWidget.flags. */
#define SHUI_WF_DEFAULT_BOOL    0x0001u
#define SHUI_WF_ALLOW_CUSTOM    0x0002u
#define SHUI_WF_SHOW_ALPHA      0x0004u
#define SHUI_WF_SHOW_THUMBS     0x0008u
#define SHUI_WF_SHOW_VISIBILITY 0x0010u
#define SHUI_WF_SHOW_OPACITY    0x0020u
#define SHUI_WF_ALLOW_REORDER   0x0040u
#define SHUI_WF_SHOW_PLAY       0x0080u
#define SHUI_WF_SHOW_RECORD     0x0100u
#define SHUI_WF_SHOW_VP_RECT    0x0200u
#define SHUI_WF_INTERACTIVE     0x0400u

/* Dialog layout kinds. */
typedef enum {
    SHUI_DLG_STACK = 0,
    SHUI_DLG_SIDEBAR,
    SHUI_DLG_TABS,
    SHUI_DLG_STUDIO
} ShuiDialogLayout;

/* Button variants. */
typedef enum {
    SHUI_BTN_DEFAULT = 0,
    SHUI_BTN_PRIMARY,
    SHUI_BTN_DANGER,
    SHUI_BTN_TOGGLE
} ShuiButtonVariant;

/* Menu item descriptor (labels are MacRoman-converted). */
typedef struct {
    char     id[65];
    char     label[44];
    char     shortcut[16];
    char     dialog_id[49];
    uint32_t cmd;
    int16_t  enable_bit;  /* -1 if omitted */
    int16_t  check_bit;   /* -1 if omitted */
    int16_t  submenu_id;  /* 0 if not a submenu */
    uint8_t  kind;        /* ShuiMenuKind */
} ShuiMenuItem;

/* Menu or hierarchical submenu descriptor (item_count <= 31). */
typedef struct {
    char     id[65];
    char     label[44];
    int16_t  menu_id;     /* 129..899 */
    uint8_t  is_submenu;
    uint16_t item_start;
    uint16_t item_count;
} ShuiMenu;

typedef struct {
    char value[49];
    char label[49];
} ShuiPopupOption;

typedef struct {
    char     id[49];
    char     label[33];
    uint32_t cmd;
    int16_t  enable_bit;
} ShuiRowButton;

typedef struct {
    char     id[49];
    char     label[49];
    char     bind[65];
    char     unit[9];
    char     str_val[129]; /* label.text or popup default value */
    double   min_val;
    double   max_val;
    double   step_val;
    double   default_val;
    uint32_t cmd;          /* primary / select cmd */
    uint32_t cmd2;         /* toggle / play cmd */
    uint32_t cmd3;         /* reorder / record cmd */
    uint16_t flags;        /* SHUI_WF_* */
    uint16_t opt_start;    /* popup options or button_row buttons start */
    uint16_t opt_count;    /* popup options or button_row buttons count */
    uint16_t bins;         /* histogram bins: 64, 128, or 256 */
    uint16_t max_swatches; /* swatch_grid: 1..256 */
    uint16_t popup_menu_id;/* 0 or 900..999 */
    uint16_t width;        /* live_canvas / minimap width */
    uint16_t height;       /* live_canvas / minimap height */
    int16_t  enable_bit;   /* -1 if omitted */
    uint8_t  type;         /* ShuiWidgetType */
    uint8_t  precision;    /* number precision: 0..4 */
    uint8_t  variant;      /* ShuiButtonVariant */
    uint8_t  columns;      /* swatch_grid or anchor_grid */
    uint8_t  rows;         /* anchor_grid */
    uint8_t  max_points;   /* curve_spline: 2..16 */
    uint8_t  row_height;   /* tree_list: 16..48 */
    uint8_t  spacing;      /* divider spacing: 0..32 */
} ShuiWidget;

typedef struct {
    char     id[49];
    char     label[41];
    char     glyph[33];
    char     shortcut[16];
    char     spring_key[16];
    uint8_t  gesture_mode; /* ShuiGestureMode */
    uint8_t  cursor_kind;  /* ShuiCursorKind */
    uint16_t opt_start;
    uint16_t opt_count;
} ShuiTool;

typedef struct {
    char     group_id[49];
    uint16_t tool_start;
    uint16_t tool_count;
} ShuiToolGroup;

typedef struct {
    char     id[49];
    char     title[33];
    char     tab_group[33];
    uint8_t  default_visible;
    uint16_t min_width;
    uint16_t min_height;
    uint16_t widget_start;
    uint16_t widget_count;
} ShuiDockPanel;

typedef struct {
    char     id[49];
    char     label[49];
    uint16_t ref_start;
    uint16_t ref_count;
} ShuiDialogSection;

typedef struct {
    char     id[49];
    char     title[49];
    uint8_t  layout;              /* ShuiDialogLayout */
    uint16_t width;
    uint16_t height;
    uint16_t preview_debounce_ms;
    uint32_t preview_cmd;
    uint32_t clear_preview_cmd;
    uint32_t commit_cmd;
    uint32_t cancel_cmd;
    uint16_t param_start;
    uint16_t param_count;
    uint16_t section_start;
    uint16_t section_count;
} ShuiDialog;

typedef struct {
    char     id[49];
    char     label[49];
    char     icon[33];
    uint32_t cmd;
    int16_t  enable_bit;
} ShuiTaskBarItem;

typedef struct {
    char     id[49];
    char     context_when[65];
    uint16_t item_start;
    uint16_t item_count;
} ShuiTaskBarGroup;

typedef struct {
    uint8_t  present;
    uint16_t max_slots;
    uint8_t  show_dirty_dot;
    uint8_t  show_close_button;
    uint32_t switch_cmd;
    uint32_t close_cmd;
    uint32_t new_cmd;
} ShuiDocTabsConfig;

/*
 * Parsed declarative ui_manifest (v1.0).
 * Allocate statically or on heap (not on PPC32 stack).
 */
typedef struct {
    char     ui_version[16];
    char     app_id[65];
    char     app_name[33];         /* MacRoman-converted */
    uint8_t  menu_auto_split;

    uint16_t top_menu_count;       /* 1..12 */
    uint16_t menu_count;           /* top-level + submenus (<= 64) */
    uint16_t menu_item_count;
    ShuiMenu     menus[SHUI_MENU_MAX_TOTAL];
    ShuiMenuItem menu_items[SHUI_MAX_MENU_ITEMS_TOTAL];

    uint8_t  has_toolbar;
    uint8_t  toolbar_max_columns;  /* 1..4, default 2 */
    uint16_t tool_group_count;
    uint16_t tool_count;
    ShuiToolGroup tool_groups[SHUI_MAX_TOOL_GROUPS];
    ShuiTool      tools[SHUI_MAX_TOOLS_TOTAL];

    uint16_t dock_panel_count;
    ShuiDockPanel dock_panels[SHUI_MAX_DOCK_PANELS];

    uint16_t dialog_count;
    uint16_t dialog_section_count;
    uint16_t section_ref_count;
    ShuiDialog        dialogs[SHUI_MAX_DIALOGS];
    ShuiDialogSection dialog_sections[SHUI_MAX_DIALOG_SECTIONS];
    uint16_t          section_refs[SHUI_MAX_SECTION_WIDGET_REFS];

    uint16_t widget_count;
    uint16_t popup_option_count;
    uint16_t row_button_count;
    ShuiWidget      widgets[SHUI_MAX_WIDGETS_TOTAL];
    ShuiPopupOption popup_options[SHUI_MAX_POPUP_OPTIONS];
    ShuiRowButton   row_buttons[SHUI_MAX_ROW_BUTTONS];

    uint16_t taskbar_group_count;
    uint16_t taskbar_item_count;
    ShuiTaskBarGroup taskbar_groups[SHUI_MAX_TASKBAR_GROUPS];
    ShuiTaskBarItem  taskbar_items[SHUI_MAX_TASKBAR_ITEMS_TOTAL];

    ShuiDocTabsConfig doc_tabs;
} ShuiManifest;

/* Public manifest, caps, bitmask, thumbnail, and encoding API. */
const char *shui_err_name(ShuiErr err);

ShuiErr shui_parse_manifest(
    const char *json,
    size_t len,
    ShuiManifest *out,
    char *err_buf,
    size_t err_cap);

ShuiErr shui_parse_ui_ops(
    const char *caps_json,
    size_t len,
    ShuiUiOps *out);

ShuiErr shui_bitmask_parse_hex(
    const char *hex,
    size_t len,
    ShuiBitmask *out);

ShuiErr shui_bitmask_from_words(
    const uint64_t *words,
    size_t count,
    ShuiBitmask *out);

ShuiErr shui_bitmask_parse_json(
    const char *json,
    size_t len,
    ShuiBitmask *out);

int shui_bitmask_get(const ShuiBitmask *mask, uint16_t bit_index);
void shui_bitmask_set(ShuiBitmask *mask, uint16_t bit_index, int value);

ShuiErr shui_thumb_decode_hdr(
    const uint8_t *buf,
    size_t len,
    ShuiThumbHdr *out);

size_t shui_utf8_to_macroman(const char *in, char *out, size_t cap);

static inline int shui_rect_contains(ShuiRect r, int x, int y)
{
    return (x >= r.x && x < (int)r.x + (int)r.w &&
            y >= r.y && y < (int)r.y + (int)r.h);
}

#ifdef __cplusplus
}
#endif

#endif /* SHUI_TYPES_H */
