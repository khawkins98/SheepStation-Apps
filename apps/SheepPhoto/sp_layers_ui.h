#ifndef SHEEPPHOTO_LAYERS_UI_H
#define SHEEPPHOTO_LAYERS_UI_H

#include "sp_state.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Full Classic Mac OS 9 Layers palette (Blend Mode popup 970/971, live Opacity
 * slider 50 with coalesced OP_EXEC drags, compact Fill Opacity readout,
 * DrawThemeListBoxFrame + vertical scrollBarProc, labSelection(0/1) highlight,
 * visibility eye toggle, group indentation, clickable [M]/[m] mask badge,
 * double-click layer row to Rename Layer..., bottom icon action buttons) and
 * History palette (scrollable named undo/redo steps with click-to-jump via
 * history.jump).
 */

/* Shared layout geometry constants ensuring >= 8 px left/right text insets. */
#define SP_LAYERS_PALETTE_W       196
#define SP_LAYERS_TEXT_LEFT       10
#define SP_LAYERS_LIST_LEFT       10
#define SP_LAYERS_LIST_RIGHT_PAD  22
#define SP_LAYERS_EYE_COL_W       20
#define SP_LAYERS_ROW_TEXT_PAD    8
#define SP_LAYERS_TEXT_RIGHT_PAD  8
#define SP_LAYERS_MASK_BADGE_W    20
#define SP_LAYERS_LIST_TOP        58
#define SP_LAYERS_ROW_H           22

#define SP_HISTORY_PALETTE_W      196
#define SP_HISTORY_TEXT_LEFT      10
#define SP_HISTORY_LIST_LEFT      10
#define SP_HISTORY_LIST_RIGHT_PAD 22
#define SP_HISTORY_ROW_TEXT_PAD   8
#define SP_HISTORY_TEXT_RIGHT_PAD 8
#define SP_HISTORY_LIST_TOP       24
#define SP_HISTORY_ROW_H          18

/* Pure-C11 geometry & hit testing for Layers & History lists and footer strip. */
int  sp_layers_visible_rows(int list_top, int list_bottom, int row_h);
int  sp_layers_display_to_index(int display_row, uint32_t layer_count);
int  sp_layers_hit_row(int lx, int ly, int list_top, int row_h, int scroll_top,
                       uint32_t layer_count, int *out_row, int *out_is_eye);
int  sp_layers_hit_mask_badge(int lx, int ly, int palette_w, int list_top,
                              int row_h, int scroll_top, const SpAppState *st,
                              int *out_layer_idx);
int  sp_layers_hit_footer_btn(int lx, int ly, int palette_h, int *out_cmd_id);
int  sp_history_hit_row(int lx, int ly, int list_top, int row_h, int scroll_top,
                        uint32_t hist_count, int *out_hist_idx);
int  sp_layers_text_insets_valid(int palette_w, int *out_label_x,
                                 int *out_row_text_x, int *out_row_text_right_margin);
int  sp_history_text_insets_valid(int palette_w, int *out_header_x,
                                  int *out_row_text_x, int *out_row_text_right_margin);

#if !defined(SP_HOST_TEST)
#include <Multiverse.h>
#include "shui_dock.h"

typedef void (*SpLayerCmdFn)(void *user, int cmd_id);
typedef void (*SpLayerOpacityFn)(void *user, uint64_t layer_id, int pct, int is_final);
typedef void (*SpLayerBlendFn)(void *user, uint64_t layer_id, const char *blend_key);
typedef void (*SpLayerEyeFn)(void *user, uint32_t layer_index);
typedef void (*SpHistoryJumpFn)(void *user, uint32_t target_index);
typedef void (*SpLayerReorderFn)(void *user, uint64_t layer_id, uint32_t to_index);
typedef void (*SpLayerRenameFn)(void *user, uint64_t layer_id, const char *new_name);
typedef void (*SpChannelSoloFn)(void *user, const char *channel_key);

typedef struct {
    void *user;
    SpLayerCmdFn     on_cmd;
    SpLayerOpacityFn on_opacity;
    SpLayerBlendFn   on_blend;
    SpLayerEyeFn     on_eye;
    SpHistoryJumpFn  on_history_jump;
    SpLayerReorderFn on_reorder;
    SpLayerRenameFn  on_rename;
    SpChannelSoloFn  on_channel;
} SpLayersCallbacks;

int  sp_layers_ui_create_mac(const SpLayout *layout);
void sp_layers_ui_resize_mac(const SpLayout *layout);
void sp_layers_ui_dispose_mac(void);
void sp_layers_ui_ensure_menus_mac(void);
void sp_layers_ui_show_layers_mac(int visible);
void sp_layers_ui_show_history_mac(int visible);
void sp_props_ui_show_mac(int visible);
WindowPtr sp_layers_ui_layers_win(void);
WindowPtr sp_layers_ui_history_win(void);
WindowPtr sp_props_ui_win(void);
void sp_layers_ui_set_thumb_mac(uint64_t layer_id, GWorldPtr gw, int w, int h);
void sp_layers_ui_clear_thumbs_mac(void);
void sp_layers_ui_set_path_info_mac(int knot_count, int closed);
void sp_layers_ui_set_action_state_mac(ShuiActionListState *act_ui);
void sp_layers_ui_sync_mac(const SpAppState *st);
void sp_layers_ui_refresh_mac(void);
void sp_props_ui_refresh_mac(void);
void sp_layers_ui_paint_layers_mac(const SpAppState *st);
void sp_layers_ui_paint_history_mac(const SpAppState *st);
void sp_props_ui_paint_mac(const SpAppState *st);
void sp_layers_ui_click_layers_mac(SpAppState *st, Point local,
                                   const SpLayersCallbacks *cb);
void sp_layers_ui_click_history_mac(SpAppState *st, Point local,
                                    const SpLayersCallbacks *cb);
void sp_props_ui_click_mac(SpAppState *st, Point local,
                           const SpLayersCallbacks *cb);
int  sp_layers_ui_handle_rename_key_mac(SpAppState *st, int ch,
                                        const SpLayersCallbacks *cb);
void sp_layers_ui_cancel_rename_mac(SpAppState *st);
#endif

#ifdef __cplusplus
}
#endif

#endif /* SHEEPPHOTO_LAYERS_UI_H */
