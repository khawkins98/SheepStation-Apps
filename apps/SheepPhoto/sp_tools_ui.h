#ifndef SHEEPPHOTO_TOOLS_UI_H
#define SHEEPPHOTO_TOOLS_UI_H

#include "sp_state.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Classic Photoshop 5.5/6.0 2-column floating Tools palette (14 crisp 16x16
 * multi-tone Classic Platinum QuickDraw glyph icons), overlapping FG/BG color
 * swatches + Swap (X) + Reset B/W (D) invoking native ColorPickerLib GetColor,
 * and complete per-tool Options floating strip covering ALL 14 tools with
 * Appearance controls (zero placeholder copy).
 */

/* Action IDs emitted by Options bar push buttons via on_cmd. */
#define SP_OPT_CMD_CROP_COMMIT   (-1001)
#define SP_OPT_CMD_CROP_CANCEL   (-1002)
#define SP_OPT_CMD_CENTER_LAYER  (-1003)
#define SP_OPT_CMD_INSERT_TEXT   (-1004)

/* Shared Brush/Eraser Tool Options bar geometry (single source of truth for
 * NewControl() bounds, QuickDraw labels/readouts, and host geometry tests). */
#define SP_OPT_MIN_W      540
#define SP_OPT_RIGHT_PAD   16

typedef struct SpBrushOptItem {
    const char *label;
    const char *worst_val;
    int label_x;
    int label_w;
    int slider_x;
    int slider_w;
    int val_x;
    int val_w;
} SpBrushOptItem;

typedef struct SpBrushOptLayout {
    int tool_name_x;
    int tool_name_w;
    SpBrushOptItem size;
    SpBrushOptItem hard;
    SpBrushOptItem op;
    SpBrushOptItem flow;
} SpBrushOptLayout;

/* Pure-C11 hit-testing & per-tool options bar summary (safe for host tests). */
void sp_tools_brush_opt_layout(SpBrushOptLayout *out);
int  sp_tools_hit_tool(int lx, int ly, SpTool *out_tool);
int  sp_tools_hit_group_flyout(int lx, int ly, SpToolGroup *out_group);
int  sp_tools_hit_fg_swatch(int lx, int ly);
int  sp_tools_hit_bg_swatch(int lx, int ly);
int  sp_tools_hit_swap(int lx, int ly);
int  sp_tools_hit_reset(int lx, int ly);
int  sp_tools_options_summary(const SpAppState *st, char *out, size_t cap);

#if !defined(SP_HOST_TEST)
#include <Multiverse.h>

typedef void (*SpToolCmdFn)(void *user, int cmd_id);

int  sp_tools_ui_create_mac(const SpLayout *layout);
void sp_tools_ui_dispose_mac(void);
void sp_tools_ui_ensure_menus_mac(void);
void sp_tools_ui_show_tools_mac(int visible);
void sp_tools_ui_show_options_mac(int visible);
WindowPtr sp_tools_ui_tools_win(void);
WindowPtr sp_tools_ui_options_win(void);
void sp_tools_ui_note_tool_mac(SpTool tool);
void sp_tools_ui_refresh_mac(const SpAppState *st);
void sp_tools_ui_paint_tools_mac(const SpAppState *st);
void sp_tools_ui_paint_options_mac(const SpAppState *st);
void sp_tools_ui_click_tools_mac(SpAppState *st, Point local,
                                 SpToolCmdFn on_cmd, void *user);
void sp_tools_ui_click_tools_ex_mac(SpAppState *st, Point local,
                                    unsigned modifiers,
                                    SpToolCmdFn on_cmd, void *user);
void sp_tools_ui_click_options_mac(SpAppState *st, Point local,
                                   SpToolCmdFn on_cmd, void *user);
void sp_tools_ui_set_update_cb_mac(void (*on_update)(void *user, WindowPtr win),
                                   void *user);
void sp_tools_ui_pick_color_mac(SpAppState *st, const char *prompt,
                                uint8_t io_rgba[4]);
#endif

#ifdef __cplusplus
}
#endif

#endif /* SHEEPPHOTO_TOOLS_UI_H */
