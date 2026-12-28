#ifndef SHUI_DOCK_H
#define SHUI_DOCK_H

#include "shui_types.h"

#if !defined(SHUI_HOST_TEST)
#include <Multiverse.h>
#endif

#ifdef __cplusplus
extern "C" {
#endif

/*
 * SheepHybridUI 1.0 reusable workspace chrome models, layout geometry,
 * hit-testers, and Classic Mac OS 9 Platinum renderers:
 *   - Flyout Toolbar (2-column slots, Shift+key cycle, popup ID 950)
 *   - Tabbed Right-Dock Container (tab strips per tab_group, ThemeBrush 1)
 *   - Thumbnail TreeList (<= 32x32 thumb slot, drag-reorder, inline rename)
 *   - Document Tab Strip (max 4 slots, active highlight, dirty dot, close)
 *   - Contextual Task Bar (context_when evaluation + horizontal action strip)
 */

/* ------------------------------------------------------------------------- */
/* 1. Flyout Toolbar                                                         */
/* ------------------------------------------------------------------------- */

typedef struct {
    int16_t origin_x;
    int16_t origin_y;
    int16_t cell_w;
    int16_t cell_h;
    int16_t pad;
    int     columns;
    int     group_count;
    int     active_group;
    int     flyout_open_group; /* -1 when closed */
    uint8_t active_tool_in_group[SHUI_MAX_TOOL_GROUPS];
    uint8_t tools_in_group[SHUI_MAX_TOOL_GROUPS];
} ShuiToolbarState;

void shui_toolbar_init(
    ShuiToolbarState *st,
    const ShuiManifest *m,
    int origin_x,
    int origin_y);
ShuiRect shui_toolbar_slot_rect(const ShuiToolbarState *st, int group_idx);
ShuiRect shui_toolbar_bounds(const ShuiToolbarState *st);
int shui_toolbar_hit_test(const ShuiToolbarState *st, int x, int y);
const ShuiTool *shui_toolbar_group_tool(
    const ShuiToolbarState *st,
    const ShuiManifest *m,
    int group_idx);
const ShuiTool *shui_toolbar_active_tool(
    const ShuiToolbarState *st,
    const ShuiManifest *m);
int shui_toolbar_select_tool_id(
    ShuiToolbarState *st,
    const ShuiManifest *m,
    const char *tool_id);
int shui_toolbar_cycle_group(ShuiToolbarState *st, int group_idx);
int shui_toolbar_handle_shift_key(
    ShuiToolbarState *st,
    const ShuiManifest *m,
    char key);
int shui_toolbar_should_open_flyout(const ShuiToolbarState *st, int group_idx);

#if !defined(SHUI_HOST_TEST)
void shui_toolbar_draw_mac(const ShuiToolbarState *st, const ShuiManifest *m);
int shui_toolbar_popup_flyout_mac(
    ShuiToolbarState *st,
    const ShuiManifest *m,
    int group_idx,
    int global_h,
    int global_v);
#endif

/* ------------------------------------------------------------------------- */
/* 2. Tabbed Right-Dock Container                                            */
/* ------------------------------------------------------------------------- */

typedef struct {
    char     tab_group[33];
    uint8_t  panel_indices[SHUI_MAX_DOCK_PANELS];
    uint8_t  panel_count;
    uint8_t  active_tab;
    int16_t  tab_h;
    ShuiRect bounds;
} ShuiDockGroupState;

typedef struct {
    ShuiDockGroupState groups[SHUI_MAX_DOCK_PANELS];
    int group_count;
} ShuiDockContainerState;

void shui_dock_init(ShuiDockContainerState *dc, const ShuiManifest *m);
int shui_dock_find_group(const ShuiDockContainerState *dc, const char *tab_group);
ShuiRect shui_dock_tab_rect(const ShuiDockGroupState *g, int tab_idx);
ShuiRect shui_dock_content_rect(const ShuiDockGroupState *g);
int shui_dock_hit_tab(const ShuiDockGroupState *g, int x, int y);
int shui_dock_switch_tab(ShuiDockGroupState *g, int tab_idx);
const ShuiDockPanel *shui_dock_active_panel(
    const ShuiDockGroupState *g,
    const ShuiManifest *m);

#if !defined(SHUI_HOST_TEST)
void shui_dock_draw_chrome_mac(
    const ShuiDockGroupState *g,
    const ShuiManifest *m,
    WindowPtr win);
#endif

/* ------------------------------------------------------------------------- */
/* 3. Thumbnail TreeList                                                     */
/* ------------------------------------------------------------------------- */

#define SHUI_TREE_HIT_NONE  0
#define SHUI_TREE_HIT_EYE   1
#define SHUI_TREE_HIT_THUMB 2
#define SHUI_TREE_HIT_BADGE 3
#define SHUI_TREE_HIT_ROW   4

typedef struct {
    uint64_t id;
    uint64_t parent_id;
    char     label[65]; /* MacRoman */
    uint8_t  depth;
    uint8_t  visible;
    uint8_t  selected;
    uint8_t  opacity;   /* 0..100 */
    uint8_t  has_mask;
    uint8_t  has_thumb;
} ShuiTreeNode;

typedef struct {
    ShuiTreeNode nodes[SHUI_TREE_MAX_ITEMS];
    int      count;
    int      active_index;
    int      scroll_top;
    int      row_height; /* 16..48, default 32 */
    int      thumb_size; /* <= 32 */
    ShuiRect bounds;

    int      dragging;
    int      drag_src_index;
    int      drag_insert_index; /* 0..count */

    int      renaming;
    int      rename_index;
    char     rename_buf[65];
} ShuiTreeState;

void shui_tree_init(ShuiTreeState *ts, ShuiRect bounds, int row_height);
int shui_tree_set_node(ShuiTreeState *ts, int index, const ShuiTreeNode *node);
ShuiRect shui_tree_row_rect(const ShuiTreeState *ts, int row_idx);
ShuiRect shui_tree_eye_rect(const ShuiTreeState *ts, int row_idx);
ShuiRect shui_tree_thumb_rect(const ShuiTreeState *ts, int row_idx);
ShuiRect shui_tree_badge_rect(const ShuiTreeState *ts, int row_idx);
int shui_tree_hit_test(const ShuiTreeState *ts, int x, int y, int *out_zone);

int shui_tree_drag_begin(ShuiTreeState *ts, int x, int y);
int shui_tree_drag_update(ShuiTreeState *ts, int x, int y);
int shui_tree_drag_commit(ShuiTreeState *ts, int *out_src, int *out_dst);
void shui_tree_drag_cancel(ShuiTreeState *ts);

int shui_tree_rename_begin(ShuiTreeState *ts, int index);
int shui_tree_rename_commit(ShuiTreeState *ts, const char *new_label_utf8);
void shui_tree_rename_cancel(ShuiTreeState *ts);

#if !defined(SHUI_HOST_TEST)
void shui_tree_blit_thumb_mac(
    ShuiRect dst_slot,
    GWorldPtr src_gw,
    int src_w,
    int src_h);
void shui_tree_draw_row_mac(
    const ShuiTreeState *ts,
    int row_idx,
    GWorldPtr thumb_gw,
    int thumb_w,
    int thumb_h);
#endif

/* ------------------------------------------------------------------------- */
/* 4. Document Tab Strip (max 4 slots)                                       */
/* ------------------------------------------------------------------------- */

#define SHUI_DOCTAB_HIT_NONE  0
#define SHUI_DOCTAB_HIT_TAB   1
#define SHUI_DOCTAB_HIT_CLOSE 2

typedef struct {
    uint32_t doc_handle;
    char     title[65]; /* MacRoman */
    uint8_t  dirty;
    uint8_t  occupied;
} ShuiDocTabEntry;

typedef struct {
    ShuiDocTabEntry slots[SHUI_DOC_TABS_STRIP_MAX];
    int      max_slots; /* 1..SHUI_DOC_TABS_STRIP_MAX (4) */
    int      active_slot;
    uint8_t  show_dirty_dot;
    uint8_t  show_close_button;
    ShuiRect bounds;
} ShuiDocTabStrip;

void shui_doctabs_init(
    ShuiDocTabStrip *dt,
    ShuiRect bounds,
    int max_slots,
    int show_dirty_dot,
    int show_close_button);
int shui_doctabs_count(const ShuiDocTabStrip *dt);
int shui_doctabs_open(
    ShuiDocTabStrip *dt,
    uint32_t doc_handle,
    const char *title_utf8,
    int dirty);
int shui_doctabs_close(ShuiDocTabStrip *dt, int slot);
int shui_doctabs_set_dirty(ShuiDocTabStrip *dt, int slot, int dirty);
int shui_doctabs_switch(ShuiDocTabStrip *dt, int slot);
ShuiRect shui_doctabs_tab_rect(const ShuiDocTabStrip *dt, int slot);
ShuiRect shui_doctabs_dirty_rect(const ShuiDocTabStrip *dt, int slot);
ShuiRect shui_doctabs_close_rect(const ShuiDocTabStrip *dt, int slot);
int shui_doctabs_hit_test(const ShuiDocTabStrip *dt, int x, int y, int *out_zone);

#if !defined(SHUI_HOST_TEST)
void shui_doctabs_draw_mac(const ShuiDocTabStrip *dt);
#endif

/* ------------------------------------------------------------------------- */
/* 5. Contextual Task Bar                                                    */
/* ------------------------------------------------------------------------- */

typedef struct {
    char    key[33];
    uint8_t value;
} ShuiContextKV;

typedef struct {
    uint8_t has_selection;
    uint8_t has_active_layer;
    uint8_t has_vector_path;
    uint8_t has_transform;
    uint8_t has_text_focus;
    ShuiContextKV custom[SHUI_MAX_TASKBAR_CUSTOM];
    int custom_count;
} ShuiTaskBarContext;

int shui_taskbar_eval_context(
    const char *context_when,
    const ShuiTaskBarContext *ctx);
int shui_taskbar_find_visible(
    const ShuiManifest *m,
    const ShuiTaskBarContext *ctx,
    int *out_group_indices,
    int max_out);
ShuiRect shui_taskbar_item_rect(
    ShuiRect bar_bounds,
    int item_idx,
    int item_count);
int shui_taskbar_hit_test(
    const ShuiManifest *m,
    const ShuiTaskBarContext *ctx,
    ShuiRect bar_bounds,
    int x,
    int y,
    uint32_t *out_cmd);

#if !defined(SHUI_HOST_TEST)
void shui_taskbar_draw_mac(
    const ShuiManifest *m,
    const ShuiTaskBarContext *ctx,
    ShuiRect bar_bounds,
    const ShuiBitmask *enable_bits);
#endif

/* ------------------------------------------------------------------------- */
/* 6. Action/Macro List Widget                                               */
/* ------------------------------------------------------------------------- */

#define SHUI_ACTION_MAX_STEPS 64u
#define SHUI_ACTION_LABEL_MAX 48u

enum {
    SHUI_ACT_BTN_REC   = 0,
    SHUI_ACT_BTN_STOP  = 1,
    SHUI_ACT_BTN_PLAY  = 2,
    SHUI_ACT_BTN_DEL   = 3,
    SHUI_ACT_BTN_CLEAR = 4,
    SHUI_ACT_BTN_COUNT = 5
};

typedef struct {
    uint8_t recording;
    int     step_count;
    int     selected_idx;
    int     scroll_idx;
    char    labels[SHUI_ACTION_MAX_STEPS][SHUI_ACTION_LABEL_MAX];
} ShuiActionListState;

void shui_action_list_init(ShuiActionListState *st);
void shui_action_list_clear(ShuiActionListState *st);
int shui_action_list_add_step(ShuiActionListState *st, const char *label);
int shui_action_list_set_steps(
    ShuiActionListState *st,
    const char *const *labels,
    int count);
ShuiRect shui_action_list_list_rect(int x, int y, int w, int h);
ShuiRect shui_action_list_btn_rect(int x, int y, int w, int h, int btn_idx);
int shui_action_list_hit_btn(int x, int y, int w, int h, int mx, int my);
int shui_action_list_hit_row(
    const ShuiActionListState *st,
    int x,
    int y,
    int w,
    int h,
    int mx,
    int my);

#if !defined(SHUI_HOST_TEST)
void shui_action_list_draw_mac(
    const ShuiActionListState *st,
    int x,
    int y,
    int w,
    int h);
#endif

#ifdef __cplusplus
}
#endif

#endif /* SHUI_DOCK_H */
