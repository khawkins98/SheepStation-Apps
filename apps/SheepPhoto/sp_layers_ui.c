#include "sp_layers_ui.h"
#include "sp_menus.h"

#include <stdio.h>
#include <string.h>

static const int kFooterCmds[7] = {
    SP_CMD_LAYER_NEW,
    SP_CMD_LAYER_NEW_GROUP,
    SP_CMD_LAYER_MASK_ADD,
    SP_CMD_LAYER_MOVE_UP,
    SP_CMD_LAYER_MOVE_DOWN,
    SP_CMD_LAYER_DUPLICATE,
    SP_CMD_LAYER_DELETE
};

int sp_layers_visible_rows(int list_top, int list_bottom, int row_h)
{
    int avail = list_bottom - (list_top + 1);
    if (row_h <= 0 || avail < row_h) return 1;
    return avail / row_h;
}

/* Photoshop top-to-bottom display order: row 0 = topmost (layer_count - 1),
   bottom row = BackgroundCanvas (index 0). */
int sp_layers_display_to_index(int display_row, uint32_t layer_count)
{
    if (layer_count == 0u || display_row < 0 || (uint32_t)display_row >= layer_count) {
        return -1;
    }
    return (int)(layer_count - 1u) - display_row;
}

int sp_layers_hit_row(int lx, int ly, int list_top, int row_h, int scroll_top,
                      uint32_t layer_count, int *out_row, int *out_is_eye)
{
    int row;
    if (lx < 6 || lx > (SP_LAYERS_PALETTE_W - SP_LAYERS_LIST_RIGHT_PAD) ||
        ly < list_top || row_h <= 0) return 0;
    row = scroll_top + (ly - list_top) / row_h;
    if (row < 0 || (uint32_t)row >= layer_count) return 0;
    if (out_row) *out_row = sp_layers_display_to_index(row, layer_count);
    if (out_is_eye) {
        *out_is_eye = (lx >= 6 && lx <= (SP_LAYERS_LIST_LEFT + SP_LAYERS_EYE_COL_W)) ? 1 : 0;
    }
    return 1;
}

int sp_layers_hit_mask_badge(int lx, int ly, int palette_w, int list_top,
                             int row_h, int scroll_top, const SpAppState *st,
                             int *out_layer_idx)
{
    int list_right, badge_x0, badge_x1, row, li;
    if (!st || row_h <= 0 || ly < list_top) return 0;
    list_right = palette_w - SP_LAYERS_LIST_RIGHT_PAD;
    badge_x1 = list_right - 4;
    badge_x0 = badge_x1 - SP_LAYERS_MASK_BADGE_W;
    if (lx < badge_x0 || lx > badge_x1) return 0;
    row = scroll_top + (ly - list_top) / row_h;
    li = sp_layers_display_to_index(row, st->layer_count);
    if (li < 0 || !st->layers[li].has_mask) return 0;
    if (out_layer_idx) *out_layer_idx = li;
    return 1;
}

int sp_layers_hit_footer_btn(int lx, int ly, int palette_h, int *out_cmd_id)
{
    int fy = palette_h - 24;
    int idx;
    if (ly < fy || ly > fy + 20 || lx < 6) return 0;
    idx = (lx - 6) / 26;
    if (idx < 0 || idx >= 7) return 0;
    if (out_cmd_id) *out_cmd_id = kFooterCmds[idx];
    return 1;
}

int sp_history_hit_row(int lx, int ly, int list_top, int row_h, int scroll_top,
                       uint32_t hist_count, int *out_hist_idx)
{
    int row;
    if (lx < 6 || lx > (SP_HISTORY_PALETTE_W - SP_HISTORY_LIST_RIGHT_PAD) ||
        ly < list_top || row_h <= 0) return 0;
    row = scroll_top + (ly - list_top) / row_h;
    if (row < 0 || (uint32_t)row >= hist_count) return 0;
    if (out_hist_idx) *out_hist_idx = row;
    return 1;
}

int sp_layers_text_insets_valid(int palette_w, int *out_label_x,
                                int *out_row_text_x, int *out_row_text_right_margin)
{
    int list_left = SP_LAYERS_LIST_LEFT;
    int list_right = palette_w - SP_LAYERS_LIST_RIGHT_PAD;
    int divider_x = list_left + SP_LAYERS_EYE_COL_W;
    int row_text_x = divider_x + SP_LAYERS_ROW_TEXT_PAD;
    int right_margin = SP_LAYERS_TEXT_RIGHT_PAD;
    int max_w = (list_right - right_margin) - row_text_x;
    if (out_label_x) *out_label_x = SP_LAYERS_TEXT_LEFT;
    if (out_row_text_x) *out_row_text_x = row_text_x;
    if (out_row_text_right_margin) *out_row_text_right_margin = right_margin;
    return (SP_LAYERS_TEXT_LEFT >= 8 &&
            list_left >= 8 &&
            (row_text_x - divider_x) >= 8 &&
            right_margin >= 8 &&
            max_w >= 80);
}

int sp_history_text_insets_valid(int palette_w, int *out_header_x,
                                 int *out_row_text_x, int *out_row_text_right_margin)
{
    int list_left = SP_HISTORY_LIST_LEFT;
    int list_right = palette_w - SP_HISTORY_LIST_RIGHT_PAD;
    int row_text_x = list_left + SP_HISTORY_ROW_TEXT_PAD;
    int right_margin = SP_HISTORY_TEXT_RIGHT_PAD;
    int max_w = (list_right - right_margin) - row_text_x;
    if (out_header_x) *out_header_x = SP_HISTORY_TEXT_LEFT;
    if (out_row_text_x) *out_row_text_x = row_text_x;
    if (out_row_text_right_margin) *out_row_text_right_margin = right_margin;
    return (SP_HISTORY_TEXT_LEFT >= 8 &&
            list_left >= 8 &&
            (row_text_x - list_left) >= 8 &&
            right_margin >= 8 &&
            max_w >= 100);
}

#if !defined(SP_HOST_TEST)
#include "LabKit.h"
#include "LabSave.h"
#include "Platinum.h"
#include "Selection.h"
#include "shui_dock.h"
#include "sp_dialog.h"

extern pascal LONGINT CreateNewWindow(UInt32 windowClass, UInt32 attributes,
                                      const Rect *contentBounds, WindowPtr *outWindow);
extern pascal LONGINT SetThemeWindowBackground(WindowPtr inWindow, short inBrush,
                                               Boolean inUpdate);
extern pascal LONGINT SetThemeBackground(short inBrush, short inDepth,
                                         Boolean inColorDev);
extern pascal LONGINT GetThemeBrushAsColor(short inBrush, short inDepth,
                                           Boolean inColorDev, RGBColor *outColor);
extern pascal LONGINT DrawThemeListBoxFrame(const Rect *inRect, unsigned long inState);
extern pascal OSErr   SetControlData(ControlHandle inControl, short inPart,
                                     ResType inTagName, LONGINT inSize, const void *inData);

static void theme_bg_apply(void)
{
    RGBColor tc;
    ForeColor(blackColor);
    if (SetThemeBackground(1 /* kThemeBrushDialogBackgroundActive */, 32, true) != 0) {
        if (GetThemeBrushAsColor(1, 32, true, &tc) == 0) {
            RGBBackColor(&tc);
        } else {
            tc.red = tc.green = tc.blue = 0xDDDDu;
            RGBBackColor(&tc);
        }
    }
}

static void theme_bg_push(RGBColor *saved_bg)
{
    GetBackColor(saved_bg);
    theme_bg_apply();
}

static void theme_bg_pop(RGBColor *saved_bg)
{
    RGBBackColor(saved_bg);
    ForeColor(blackColor);
}

enum {
    kLFloatClass      = 5u,
    kLFloatCloseAttr  = 1u,
    kLPopupTag        = 'mhan',
    kLTabH            = 18,
    kLListTop         = SP_LAYERS_LIST_TOP + kLTabH,
    kLRowH            = SP_LAYERS_ROW_H,
    kLThumbSz         = 18,
    kHListTop         = SP_HISTORY_LIST_TOP + kLTabH,
    kHRowH            = SP_HISTORY_ROW_H
};

typedef struct {
    uint64_t  layer_id;
    GWorldPtr gw;
    int       w;
    int       h;
} SpLayerThumbRef;

static WindowPtr     s_layers_win = NULL;
static WindowPtr     s_hist_win = NULL;
static WindowPtr     s_props_win = NULL;
static int           s_layers_w = SP_LAYERS_PALETTE_W;
static int           s_layers_h = 256;
static int           s_hist_w = SP_HISTORY_PALETTE_W;
static int           s_hist_h = 160;
static int           s_props_w = 196;
static int           s_props_h = 168;
static int           s_layers_scroll_top = 0;
static int           s_hist_scroll_top = 0;
static int           s_active_channel_idx = 0; /* 0=rgb,1=r,2=g,3=b,4=a,5=mask */
static int           s_path_knot_count = 0;
static int           s_path_closed = 0;
static ShuiActionListState *s_action_ui = NULL;

static ControlHandle s_blend_popup = NULL;
static MenuHandle    s_blend_menu = NULL;
static MenuHandle    s_blend_more_menu = NULL;
static ControlHandle s_opacity_slider = NULL;
static ControlHandle s_layers_vscroll = NULL;
static ControlHandle s_hist_vscroll = NULL;

static SpLayerThumbRef s_thumb_refs[SP_MAX_LAYERS];
static TEHandle      s_rename_te = NULL;
static Rect          s_rename_rect;
static uint64_t      s_rename_layer_id = 0u;

static const SpLayersCallbacks *s_live_cb = NULL;
static SpAppState              *s_live_st = NULL;
static int                      s_opacity_last_val = -1;
static int                      s_blend_display_idx = 0;
static ULONGINT                 s_last_row_click_ticks = 0;
static int                      s_last_row_click_idx = -1;

WindowPtr sp_layers_ui_layers_win(void)  { return s_layers_win; }
WindowPtr sp_layers_ui_history_win(void) { return s_hist_win; }
WindowPtr sp_props_ui_win(void)          { return s_props_win; }

void sp_layers_ui_set_path_info_mac(int knot_count, int closed)
{
    s_path_knot_count = (knot_count < 0) ? 0 : knot_count;
    s_path_closed = closed ? 1 : 0;
}

void sp_layers_ui_set_action_state_mac(ShuiActionListState *act_ui)
{
    s_action_ui = act_ui;
}

static void path_btn_rect(int idx, Rect *out)
{
    int col = idx & 1;
    int row = (idx >> 1) & 1;
    int bx0 = (col == 0) ? 10 : 102;
    int bw = (col == 0) ? 84 : (s_layers_w - 10 - bx0);
    int by0 = kLTabH + 80 + row * 28;
    SetRect(out, (short)bx0, (short)by0, (short)(bx0 + bw), (short)(by0 + 22));
}

static void draw_dock_tab_strip(int total_w, const char *const *labels,
                                int count, int active_idx,
                                unsigned long bg, unsigned long fg)
{
    int i, tw;
    if (count <= 0) return;
    tw = total_w / count;
    for (i = 0; i < count; ++i) {
        int tx = i * tw;
        int w = (i == count - 1) ? (total_w - tx) : tw;
        int act = (i == active_idx);
        bevel(tx, 0, w, kLTabH, act ? paper : bg, act ? 1 : 0);
        color(fg);
        font(9, act ? bold : normal, fg);
        clipped(tx + 6, 12, w - 10, (char *)labels[i]);
    }
    boxFill(0, kLTabH, total_w, 1, shade);
}

void sp_layers_ui_set_thumb_mac(uint64_t layer_id, GWorldPtr gw, int w, int h)
{
    int i, free_idx = -1;
    if (layer_id == 0u) return;
    for (i = 0; i < (int)SP_MAX_LAYERS; ++i) {
        if (s_thumb_refs[i].layer_id == layer_id) {
            s_thumb_refs[i].gw = gw;
            s_thumb_refs[i].w = w;
            s_thumb_refs[i].h = h;
            return;
        }
        if (free_idx < 0 && s_thumb_refs[i].layer_id == 0u) free_idx = i;
    }
    if (free_idx >= 0) {
        s_thumb_refs[free_idx].layer_id = layer_id;
        s_thumb_refs[free_idx].gw = gw;
        s_thumb_refs[free_idx].w = w;
        s_thumb_refs[free_idx].h = h;
    }
}

void sp_layers_ui_clear_thumbs_mac(void)
{
    memset(s_thumb_refs, 0, sizeof(s_thumb_refs));
}

static const SpLayerThumbRef *find_thumb_ref(uint64_t layer_id)
{
    int i;
    if (layer_id == 0u) return NULL;
    for (i = 0; i < (int)SP_MAX_LAYERS; ++i) {
        if (s_thumb_refs[i].layer_id == layer_id && s_thumb_refs[i].gw &&
            s_thumb_refs[i].w > 0 && s_thumb_refs[i].h > 0) {
            return &s_thumb_refs[i];
        }
    }
    return NULL;
}

static int blend_idx_for_name(const char *name)
{
    uint32_t i;
    if (!name || !name[0]) return 0;
    for (i = 0; i < SP_BLEND_MODE_COUNT; ++i) {
        if (strcmp(name, sp_blend_mode_key(i)) == 0 ||
            strcmp(name, sp_blend_mode_label(i)) == 0) {
            return (int)i;
        }
    }
    return 0;
}

static pascal void opacity_drag_action(ControlHandle ctrl, short part)
{
    GrafPtr saved_port;
    int pct;
    (void)part;
    if (!ctrl || !s_live_st || !s_live_cb || !s_live_cb->on_opacity) return;
    if (s_live_st->selected_layer >= s_live_st->layer_count) return;
    pct = (int)GetControlValue(ctrl);
    if (pct == s_opacity_last_val) return;
    s_opacity_last_val = pct;
    GetPort(&saved_port);
    s_live_cb->on_opacity(s_live_cb->user,
                          s_live_st->layers[s_live_st->selected_layer].id,
                          pct, 0);
    if (s_layers_win) {
        SetPort(s_layers_win);
        theme_bg_apply();
    }
    SetPort(saved_port);
}

int sp_layers_ui_create_mac(const SpLayout *layout)
{
    Rect r;
    Str255 t;
    uint32_t i;
    if (!layout) return 0;

    s_layers_w = SP_LAYERS_PALETTE_W;
    s_layers_h = layout->layers_h;
    if (s_layers_h < 200) s_layers_h = 200;

    SetRect(&r, layout->layers_x, layout->layers_y,
            layout->layers_x + s_layers_w, layout->layers_y + s_layers_h);
    if (CreateNewWindow(kLFloatClass, kLFloatCloseAttr, &r, &s_layers_win) != 0 || !s_layers_win) {
        return 0;
    }
    LabPString(t, "Layers");
    SetWTitle(s_layers_win, t);
    (void)SetThemeWindowBackground(s_layers_win, 1, true);
    SetPort(s_layers_win);

    /* Blend Mode popup menu (28 Photoshop + 6 Paint.NET = 34 modes, <=31 per menu). */
    s_blend_menu = NewMenu(970, (ConstStr255Param)"\000");
    s_blend_more_menu = NewMenu(971, (ConstStr255Param)"\000");
    if (s_blend_menu && s_blend_more_menu) {
        for (i = 0; i < 28u; ++i) {
            LabPString(t, sp_blend_mode_label(i));
            AppendMenu(s_blend_menu, t);
        }
        LabPString(t, "More");
        AppendMenu(s_blend_menu, t);
        SetItemCmd(s_blend_menu, 29, 0x1B);
        SetItemMark(s_blend_menu, 29, 971);
        for (i = 28u; i < SP_BLEND_MODE_COUNT; ++i) {
            LabPString(t, sp_blend_mode_label(i));
            AppendMenu(s_blend_more_menu, t);
        }
        InsertMenu(s_blend_menu, -1);
        InsertMenu(s_blend_more_menu, -1);
    }

    SetRect(&r, SP_LAYERS_LIST_LEFT, 6 + kLTabH, 120, 28 + kLTabH);
    s_blend_popup = NewControl(s_layers_win, &r, (ConstStr255Param)"\000", true,
                               0, 970, 0, SP_CTRL_POPUP_BUTTON, 1);
    if (s_blend_popup && s_blend_menu) {
        (void)SetControlData(s_blend_popup, 0, kLPopupTag, sizeof(MenuHandle), &s_blend_menu);
        SetControlMaximum(s_blend_popup, 29);
        SetControlValue(s_blend_popup, 1);
    }

    /* Slider offset to x=62 so "Opacity" label at x=10 never collides with slider thumb. */
    SetRect(&r, 62, 33 + kLTabH, 148, 51 + kLTabH);
    s_opacity_slider = NewControl(s_layers_win, &r, (ConstStr255Param)"\000", true,
                                  100, 0, 100, SP_CTRL_SLIDER, 2);

    SetRect(&r, s_layers_w - SP_LAYERS_LIST_RIGHT_PAD, kLListTop, s_layers_w - 6, s_layers_h - 30);
    s_layers_vscroll = NewControl(s_layers_win, &r, (ConstStr255Param)"\000", true,
                                  0, 0, 0, scrollBarProc, 3);
    if (layout->layers_default_vis) ShowWindow(s_layers_win);

    /* History floating palette. */
    s_hist_w = SP_HISTORY_PALETTE_W;
    s_hist_h = layout->history_h;
    if (s_hist_h < 120) s_hist_h = 120;
    SetRect(&r, layout->history_x, layout->history_y,
            layout->history_x + s_hist_w, layout->history_y + s_hist_h);
    if (CreateNewWindow(kLFloatClass, kLFloatCloseAttr, &r, &s_hist_win) == 0 && s_hist_win) {
        LabPString(t, "History");
        SetWTitle(s_hist_win, t);
        (void)SetThemeWindowBackground(s_hist_win, 1, true);
        SetPort(s_hist_win);
        SetRect(&r, s_hist_w - SP_HISTORY_LIST_RIGHT_PAD, kHListTop, s_hist_w - 6, s_hist_h - 8);
        s_hist_vscroll = NewControl(s_hist_win, &r, (ConstStr255Param)"\000", true,
                                    0, 0, 0, scrollBarProc, 1);
        if (layout->history_default_vis) ShowWindow(s_hist_win);
    }

    /* Properties / Adjustments / Brushes floating dock group (SP_DOCK_PROPS). */
    s_props_w = layout->dock_w[SP_DOCK_PROPS] > 0 ? layout->dock_w[SP_DOCK_PROPS] : 196;
    s_props_h = layout->dock_h[SP_DOCK_PROPS] > 0 ? layout->dock_h[SP_DOCK_PROPS] : 168;
    SetRect(&r, (short)layout->dock_x[SP_DOCK_PROPS], (short)layout->dock_y[SP_DOCK_PROPS],
            (short)(layout->dock_x[SP_DOCK_PROPS] + s_props_w),
            (short)(layout->dock_y[SP_DOCK_PROPS] + s_props_h));
    if (CreateNewWindow(kLFloatClass, kLFloatCloseAttr, &r, &s_props_win) == 0 && s_props_win) {
        LabPString(t, "Properties");
        SetWTitle(s_props_win, t);
        (void)SetThemeWindowBackground(s_props_win, 1, true);
        if (layout->dock_default_vis[SP_DOCK_PROPS]) ShowWindow(s_props_win);
    }
    return 1;
}

void sp_layers_ui_resize_mac(const SpLayout *layout)
{
    GrafPtr saved_port;
    RGBColor saved_bg;
    Rect r;
    if (!layout) return;
    GetPort(&saved_port);
    s_layers_h = layout->layers_h;
    if (s_layers_h < 200) s_layers_h = 200;
    s_hist_h = layout->history_h;
    if (s_hist_h < 120) s_hist_h = 120;
    s_props_h = layout->dock_h[SP_DOCK_PROPS] > 0 ? layout->dock_h[SP_DOCK_PROPS] : 168;
    if (s_props_h < 120) s_props_h = 120;

    if (s_layers_win) {
        SizeWindow(s_layers_win, (short)s_layers_w, (short)s_layers_h, true);
        SetPort(s_layers_win);
        if (s_layers_vscroll) {
            int sh = (s_layers_h - 30) - kLListTop;
            if (sh < 16) sh = 16;
            theme_bg_push(&saved_bg);
            MoveControl(s_layers_vscroll, (short)(s_layers_w - SP_LAYERS_LIST_RIGHT_PAD), (short)kLListTop);
            SizeControl(s_layers_vscroll, 16, (short)sh);
            theme_bg_pop(&saved_bg);
        }
        SetRect(&r, 0, 0, (short)s_layers_w, (short)s_layers_h);
        InvalRect(&r);
    }
    if (s_hist_win) {
        SizeWindow(s_hist_win, (short)s_hist_w, (short)s_hist_h, true);
        SetPort(s_hist_win);
        if (s_hist_vscroll) {
            int sh = (s_hist_h - 8) - kHListTop;
            if (sh < 16) sh = 16;
            theme_bg_push(&saved_bg);
            MoveControl(s_hist_vscroll, (short)(s_hist_w - SP_HISTORY_LIST_RIGHT_PAD), (short)kHListTop);
            SizeControl(s_hist_vscroll, 16, (short)sh);
            theme_bg_pop(&saved_bg);
        }
        SetRect(&r, 0, 0, (short)s_hist_w, (short)s_hist_h);
        InvalRect(&r);
    }
    if (s_props_win) {
        SizeWindow(s_props_win, (short)s_props_w, (short)s_props_h, true);
        SetPort(s_props_win);
        SetRect(&r, 0, 0, (short)s_props_w, (short)s_props_h);
        InvalRect(&r);
    }
    SetPort(saved_port);
}

void sp_layers_ui_ensure_menus_mac(void)
{
    if (s_blend_menu && GetMenuHandle(970) == NULL) {
        InsertMenu(s_blend_menu, -1);
    }
    if (s_blend_more_menu && GetMenuHandle(971) == NULL) {
        InsertMenu(s_blend_more_menu, -1);
    }
}

void sp_layers_ui_dispose_mac(void)
{
    if (s_rename_te) {
        TEDispose(s_rename_te);
        s_rename_te = NULL;
    }
    if (s_props_win) {
        DisposeWindow(s_props_win);
        s_props_win = NULL;
    }
    if (s_layers_win) {
        KillControls(s_layers_win);
        DisposeWindow(s_layers_win);
        s_layers_win = NULL;
    }
    if (s_blend_menu) { DeleteMenu(970); DisposeMenu(s_blend_menu); s_blend_menu = NULL; }
    if (s_blend_more_menu) { DeleteMenu(971); DisposeMenu(s_blend_more_menu); s_blend_more_menu = NULL; }
    if (s_hist_win) {
        KillControls(s_hist_win);
        DisposeWindow(s_hist_win);
        s_hist_win = NULL;
    }
    sp_layers_ui_clear_thumbs_mac();
}

void sp_layers_ui_show_layers_mac(int visible)
{
    if (!s_layers_win) return;
    if (visible) { ShowWindow(s_layers_win); BringToFront(s_layers_win); }
    else {
        if (s_rename_te) {
            sp_layers_ui_cancel_rename_mac(s_live_st);
        }
        HideWindow(s_layers_win);
    }
}

void sp_layers_ui_show_history_mac(int visible)
{
    if (!s_hist_win) return;
    if (visible) { ShowWindow(s_hist_win); BringToFront(s_hist_win); }
    else HideWindow(s_hist_win);
}

void sp_props_ui_show_mac(int visible)
{
    if (!s_props_win) return;
    if (visible) { ShowWindow(s_props_win); BringToFront(s_props_win); }
    else HideWindow(s_props_win);
}

void sp_props_ui_refresh_mac(void)
{
    Rect r;
    GrafPtr saved;
    if (!s_props_win) return;
    GetPort(&saved);
    SetPort(s_props_win);
    SetRect(&r, 0, 0, (short)s_props_w, (short)s_props_h);
    InvalRect(&r);
    SetPort(saved);
}

void sp_layers_ui_sync_mac(const SpAppState *st)
{
    GrafPtr saved_port;
    RGBColor saved_bg;
    int vis_rows, max_top;
    int ltab, htab;
    if (!st) return;
    ltab = (int)st->dock_active_tab[SP_DOCK_LAYERS];
    htab = (int)st->dock_active_tab[SP_DOCK_HISTORY];
    GetPort(&saved_port);
    if (s_layers_win) {
        SetPort(s_layers_win);
        theme_bg_push(&saved_bg);
        if (s_blend_popup) {
            if (ltab == 0) ShowControl(s_blend_popup);
            else HideControl(s_blend_popup);
        }
        if (s_opacity_slider) {
            if (ltab == 0) ShowControl(s_opacity_slider);
            else HideControl(s_opacity_slider);
        }
        if (s_layers_vscroll) {
            if (ltab == 0) ShowControl(s_layers_vscroll);
            else HideControl(s_layers_vscroll);
        }
        if (st->layer_count > 0 && st->selected_layer < st->layer_count) {
            const SpLayer *ly = &st->layers[st->selected_layer];
            int bidx = blend_idx_for_name(ly->blend_mode);
            s_blend_display_idx = bidx;
            if (s_opacity_slider) SetControlValue(s_opacity_slider, (short)ly->opacity_pct);
            if (s_blend_popup) {
                if (bidx < 28) SetControlValue(s_blend_popup, (short)(bidx + 1));
                else SetControlValue(s_blend_popup, 29); /* "More" submenu active */
            }
        }
        if (s_layers_vscroll) {
            vis_rows = sp_layers_visible_rows(kLListTop, s_layers_h - 30, kLRowH);
            max_top = ((int)st->layer_count > vis_rows) ? ((int)st->layer_count - vis_rows) : 0;
            if (s_layers_scroll_top < 0) s_layers_scroll_top = 0;
            if (s_layers_scroll_top > max_top) s_layers_scroll_top = max_top;
            SetControlMaximum(s_layers_vscroll, (short)max_top);
            SetControlValue(s_layers_vscroll, (short)s_layers_scroll_top);
        }
        theme_bg_pop(&saved_bg);
    }
    if (s_hist_win && s_hist_vscroll) {
        SetPort(s_hist_win);
        theme_bg_push(&saved_bg);
        if (htab == 0) ShowControl(s_hist_vscroll);
        else HideControl(s_hist_vscroll);
        vis_rows = sp_layers_visible_rows(kHListTop, s_hist_h - 8, kHRowH);
        max_top = ((int)st->history_len > vis_rows) ? ((int)st->history_len - vis_rows) : 0;
        if ((int)st->history_index < s_hist_scroll_top) {
            s_hist_scroll_top = (int)st->history_index;
        } else if ((int)st->history_index >= s_hist_scroll_top + vis_rows) {
            s_hist_scroll_top = (int)st->history_index - vis_rows + 1;
        }
        if (s_hist_scroll_top < 0) s_hist_scroll_top = 0;
        if (s_hist_scroll_top > max_top) s_hist_scroll_top = max_top;
        SetControlMaximum(s_hist_vscroll, (short)max_top);
        SetControlValue(s_hist_vscroll, (short)s_hist_scroll_top);
        theme_bg_pop(&saved_bg);
    }
    SetPort(saved_port);
}

void sp_layers_ui_refresh_mac(void)
{
    Rect r;
    GrafPtr saved;
    GetPort(&saved);
    if (s_layers_win) {
        SetPort(s_layers_win);
        SetRect(&r, 0, 0, (short)s_layers_w, (short)s_layers_h);
        InvalRect(&r);
    }
    if (s_hist_win) {
        SetPort(s_hist_win);
        SetRect(&r, 0, 0, (short)s_hist_w, (short)s_hist_h);
        InvalRect(&r);
    }
    SetPort(saved);
}

static void draw_eye_icon(int x, int y, int visible, unsigned long fg)
{
    Rect r;
    if (visible) {
        SetRect(&r, (short)(x + 1), (short)(y + 4), (short)(x + 13), (short)(y + 12));
        color(fg);
        FrameOval(&r);
        SetRect(&r, (short)(x + 5), (short)(y + 6), (short)(x + 9), (short)(y + 10));
        PaintOval(&r);
    } else {
        color(shade);
        MoveTo((short)(x + 3), (short)(y + 8));
        LineTo((short)(x + 11), (short)(y + 8));
    }
}

void sp_layers_ui_paint_layers_mac(const SpAppState *st)
{
    unsigned long bg = LabSurface();
    unsigned long fg = LabText();
    unsigned long sel_bg = labSelection(0);
    unsigned long sel_fg = labSelection(1);
    Rect list_r, clip_r;
    RgnHandle saved_clip;
    int y, drow, fy, i, divider_x, text_x, ltab;
    char buf[80], mbuf[64];
    static const char *const kBtnGlyphs[7] = {"+", "G", "M", "^", "v", "D", "-"};
    static const char *const kLTabs[3] = {"Layers", "Chans", "Paths"};
    static const char *const kChanLabels[6] = {"RGB (All)", "Red", "Green", "Blue", "Alpha", "Mask"};

    if (!s_layers_win || !st) return;
    ltab = (int)st->dock_active_tab[SP_DOCK_LAYERS];
    saved_clip = NewRgn();
    if (saved_clip) GetClip(saved_clip);
    SetRect(&clip_r, 0, 0, (short)s_layers_w, (short)s_layers_h);
    ClipRect(&clip_r);
    PenNormal();

    boxFill(0, 0, s_layers_w, s_layers_h, bg);
    draw_dock_tab_strip(s_layers_w, kLTabs, 3, ltab, bg, fg);

    if (ltab == 1) {
        /* Channels tab: clickable RGB/R/G/B/A/Mask rows -> channel.setSolo. */
        int cy = kLTabH + 14;
        for (i = 0; i < 6; ++i) {
            int sel = (i == s_active_channel_idx);
            bevel(10, cy, s_layers_w - 20, 22, sel ? sel_bg : paper, sel ? 1 : 0);
            color(sel ? sel_fg : fg);
            font(9, sel ? bold : normal, sel ? sel_fg : fg);
            clipped(18, cy + 14, s_layers_w - 36, (char *)kChanLabels[i]);
            cy += 26;
        }
        color(fg);
        font(9, normal, shade);
        clipped(10, cy + 16, s_layers_w - 20, "Click channel to solo.");
        if (saved_clip) {
            SetClip(saved_clip);
            DisposeRgn(saved_clip);
        }
        return;
    }
    if (ltab == 2) {
        /* Paths tab: live knot count + closed state + 4 Platinum action buttons. */
        static const char *const kPathBtnLabels[4] = {"Fill", "Stroke", "To Sel", "Clear"};
        font(9, bold, fg);
        label(12, kLTabH + 22, "Work Path");
        font(9, normal, fg);
        snprintf(buf, sizeof(buf), "Knots: %d (%s)",
                 s_path_knot_count, s_path_closed ? "closed" : "open");
        clipped(12, kLTabH + 40, s_layers_w - 24, buf);
        font(9, normal, shade);
        clipped(12, kLTabH + 56, s_layers_w - 24, "Pen: click/drag, Ret commits.");
        for (i = 0; i < 4; ++i) {
            Rect br;
            int bw, bh;
            path_btn_rect(i, &br);
            bw = br.right - br.left;
            bh = br.bottom - br.top;
            bevel(br.left, br.top, bw, bh, bg, 0);
            color(fg);
            font(9, bold, fg);
            clipped(br.left + 14, br.top + 14, bw - 16, (char *)kPathBtnLabels[i]);
        }
        color(fg);
        if (saved_clip) {
            SetClip(saved_clip);
            DisposeRgn(saved_clip);
        }
        return;
    }

    font(9, normal, fg);
    if (s_blend_display_idx >= 28 && s_blend_display_idx < (int)SP_BLEND_MODE_COUNT) {
        snprintf(buf, sizeof(buf), "%s", sp_blend_mode_label((uint32_t)s_blend_display_idx));
        clipped(126, 20 + kLTabH, s_layers_w - 134, buf);
    } else if (st->doc_loaded && st->selected_layer < st->layer_count) {
        snprintf(buf, sizeof(buf), "Fill %u%%", (unsigned)st->layers[st->selected_layer].fill_opacity_pct);
        clipped(126, 20 + kLTabH, s_layers_w - 134, buf);
    }

    label(SP_LAYERS_TEXT_LEFT, 45 + kLTabH, "Opacity");
    if (st->doc_loaded && st->selected_layer < st->layer_count) {
        snprintf(buf, sizeof(buf), "%u%%", (unsigned)st->layers[st->selected_layer].opacity_pct);
    } else {
        snprintf(buf, sizeof(buf), "--");
    }
    label(154, 45 + kLTabH, buf);

    /* List box framed by Appearance Manager with >= 8 px outer inset from window edge. */
    SetRect(&list_r, SP_LAYERS_LIST_LEFT, kLListTop,
            s_layers_w - SP_LAYERS_LIST_RIGHT_PAD, s_layers_h - 30);
    ForeColor(blackColor);
    BackColor(whiteColor);
    boxFill(list_r.left, list_r.top,
            list_r.right - list_r.left, list_r.bottom - list_r.top, paper);
    (void)DrawThemeListBoxFrame(&list_r, 1);

    divider_x = list_r.left + SP_LAYERS_EYE_COL_W;
    text_x = divider_x + 2 + kLThumbSz + 4;

    /* Photoshop top-to-bottom order: topmost layer at display row 0. */
    y = kLListTop + 1;
    for (drow = s_layers_scroll_top;
         drow < (int)st->layer_count && y + kLRowH <= list_r.bottom;
         ++drow) {
        int li = sp_layers_display_to_index(drow, st->layer_count);
        const SpLayer *ly;
        const SpLayerThumbRef *tr;
        int sel, indent, text_right;
        ShuiRect thumb_slot;
        if (li < 0) break;
        ly = &st->layers[li];
        sel = ((uint32_t)li == st->selected_layer);
        indent = (int)ly->depth * 8;
        if (sel) {
            boxFill(list_r.left + 1, y, list_r.right - list_r.left - 2, kLRowH - 1, sel_bg);
        }
        draw_eye_icon(list_r.left + 3, y + 3, ly->visible, sel ? sel_fg : fg);
        boxFill(divider_x, y, 1, kLRowH - 1, shade);

        /* Layer thumbnail slot (<= 18x18 inside 22px row, CopyBits via SheepHybridUI). */
        thumb_slot.x = (int16_t)(divider_x + 2);
        thumb_slot.y = (int16_t)(y + 2);
        thumb_slot.w = (int16_t)kLThumbSz;
        thumb_slot.h = (int16_t)kLThumbSz;
        boxFill(thumb_slot.x, thumb_slot.y, thumb_slot.w, thumb_slot.h, 0xEAEAEAu);
        tr = find_thumb_ref(ly->id);
        if (tr) {
            shui_tree_blit_thumb_mac(thumb_slot, tr->gw, tr->w, tr->h);
        }
        {
            Rect tfr;
            SetRect(&tfr, thumb_slot.x, thumb_slot.y,
                    (short)(thumb_slot.x + thumb_slot.w),
                    (short)(thumb_slot.y + thumb_slot.h));
            color(shade);
            FrameRect(&tfr);
        }

        text_right = list_r.right - SP_LAYERS_TEXT_RIGHT_PAD;
        if (ly->has_mask) {
            int bx1 = list_r.right - 4;
            int bx0 = bx1 - SP_LAYERS_MASK_BADGE_W;
            bevel(bx0, y + 3, SP_LAYERS_MASK_BADGE_W, 15,
                  ly->mask_enabled ? paper : bg, ly->mask_enabled ? 1 : 0);
            font(9, bold, ly->mask_enabled ? ink : shade);
            label(bx0 + 4, y + 14, ly->mask_enabled ? "M" : "m");
            text_right = bx0 - 4;
        }

        if (st->rename_active && st->rename_layer_idx == li && s_rename_te) {
            boxFill(s_rename_rect.left - 1, s_rename_rect.top - 1,
                    (s_rename_rect.right - s_rename_rect.left) + 2,
                    (s_rename_rect.bottom - s_rename_rect.top) + 2, paper);
            color(fg);
            FrameRect(&s_rename_rect);
            TEUpdate(&s_rename_rect, s_rename_te);
        } else {
            font(9, sel ? bold : normal, sel ? sel_fg : ink);
            sp_utf8_to_macroman(ly->name, mbuf, sizeof(mbuf));
            snprintf(buf, sizeof(buf), "%s%s%s%s%s",
                     ly->is_group ? "[G] " : "",
                     ly->is_text ? "[T] " : "",
                     ly->is_adjustment ? "[A] " : "",
                     ly->is_shape ? "[S] " : "",
                     mbuf);
            if (text_right > text_x + indent + 12) {
                clipped(text_x + indent, y + 14, text_right - (text_x + indent), buf);
            }
        }
        /* Drag-to-reorder insertion indicator line. */
        if (st->drag_src_layer >= 0 && st->drag_target_idx == li) {
            boxFill(list_r.left + 1, y, list_r.right - list_r.left - 2, 2, 0x3066AAu);
        }
        y += kLRowH;
    }

    /* Footer bevel icon action buttons: New, Group, Mask, Up, Down, Dup, Del. */
    fy = s_layers_h - 24;
    for (i = 0; i < 7; ++i) {
        int bx = 6 + i * 26;
        bevel(bx, fy, 24, 20, bg, 0);
        font(10, bold, fg);
        label(bx + 8, fy + 14, kBtnGlyphs[i]);
    }

    {
        RGBColor saved_bg;
        theme_bg_push(&saved_bg);
        DrawControls(s_layers_win);
        theme_bg_pop(&saved_bg);
    }
    if (saved_clip) {
        SetClip(saved_clip);
        DisposeRgn(saved_clip);
    }
}

void sp_layers_ui_paint_history_mac(const SpAppState *st)
{
    unsigned long bg = LabSurface();
    unsigned long fg = LabText();
    unsigned long sel_bg = labSelection(0);
    unsigned long sel_fg = labSelection(1);
    Rect list_r, clip_r;
    RgnHandle saved_clip;
    int y, i, text_x, max_w, htab;
    char buf[48], mbuf[48];
    static const char *const kHTabs[2] = {"History", "Actions"};

    if (!s_hist_win || !st) return;
    htab = (int)st->dock_active_tab[SP_DOCK_HISTORY];
    saved_clip = NewRgn();
    if (saved_clip) GetClip(saved_clip);
    SetRect(&clip_r, 0, 0, (short)s_hist_w, (short)s_hist_h);
    ClipRect(&clip_r);
    PenNormal();

    boxFill(0, 0, s_hist_w, s_hist_h, bg);
    draw_dock_tab_strip(s_hist_w, kHTabs, 2, htab, bg, fg);

    if (htab == 1) {
        if (s_action_ui) {
            shui_action_list_draw_mac(s_action_ui, 6, kLTabH + 6,
                                      s_hist_w - 12, s_hist_h - kLTabH - 12);
        } else {
            font(9, bold, fg);
            label(12, kLTabH + 26, "Actions");
            font(9, normal, shade);
            clipped(12, kLTabH + 46, s_hist_w - 24, "No actions state.");
        }
        if (saved_clip) {
            SetClip(saved_clip);
            DisposeRgn(saved_clip);
        }
        return;
    }

    font(9, bold, fg);
    snprintf(buf, sizeof(buf), "History (%u)", (unsigned)st->history_len);
    label(SP_HISTORY_TEXT_LEFT, 16 + kLTabH, buf);

    SetRect(&list_r, SP_HISTORY_LIST_LEFT, kHListTop,
            s_hist_w - SP_HISTORY_LIST_RIGHT_PAD, s_hist_h - 8);
    ForeColor(blackColor);
    BackColor(whiteColor);
    boxFill(list_r.left, list_r.top,
            list_r.right - list_r.left, list_r.bottom - list_r.top, paper);
    (void)DrawThemeListBoxFrame(&list_r, 1);

    text_x = list_r.left + SP_HISTORY_ROW_TEXT_PAD;
    max_w = (list_r.right - SP_HISTORY_TEXT_RIGHT_PAD) - text_x;
    y = kHListTop + 1;
    for (i = s_hist_scroll_top;
         i < (int)st->history_len && y + kHRowH <= list_r.bottom;
         ++i) {
        const SpHistoryItem *hi = &st->history[i];
        int active = (hi->active || (uint32_t)i == st->history_index);
        if (active) {
            boxFill(list_r.left + 1, y, list_r.right - list_r.left - 2, kHRowH - 1, sel_bg);
        }
        font(9, active ? bold : normal,
             active ? sel_fg : (((uint32_t)i > st->history_index) ? shade : ink));
        sp_utf8_to_macroman(hi->label, mbuf, sizeof(mbuf));
        if (max_w > 12) {
            clipped(text_x, y + 13, max_w, mbuf);
        }
        y += kHRowH;
    }

    {
        RGBColor saved_bg;
        theme_bg_push(&saved_bg);
        DrawControls(s_hist_win);
        theme_bg_pop(&saved_bg);
    }
    if (saved_clip) {
        SetClip(saved_clip);
        DisposeRgn(saved_clip);
    }
}

void sp_props_ui_paint_mac(const SpAppState *st)
{
    unsigned long bg = LabSurface();
    unsigned long fg = LabText();
    int ptab, i;
    char buf[80], mbuf[64];
    static const char *const kPTabs[3] = {"Props", "Adjust", "Brush"};
    static const char *const kAdjLabels[7] = {
        "Levels...", "Curves...", "Hue/Sat...", "Color Bal...",
        "Invert", "Posterize...", "Threshold..."
    };
    static const int kBrushSizes[5] = {4, 8, 16, 32, 64};

    if (!s_props_win || !st) return;
    ptab = (int)st->dock_active_tab[SP_DOCK_PROPS];
    boxFill(0, 0, s_props_w, s_props_h, bg);
    draw_dock_tab_strip(s_props_w, kPTabs, 3, ptab, bg, fg);

    if (ptab == 0) {
        font(9, bold, fg);
        if (st->doc_loaded && st->selected_layer < st->layer_count) {
            const SpLayer *ly = &st->layers[st->selected_layer];
            const char *kind_str = ly->is_group ? "Group" :
                                   (ly->is_text ? "Text" :
                                   (ly->is_adjustment ? "Adjustment" :
                                   (ly->is_shape ? "Shape" : "Raster")));
            const char *ctx_btn = ly->is_adjustment ? "Edit Adj..." :
                                  (ly->is_text ? "Edit Text..." :
                                  (ly->is_shape ? "Rasterize" : NULL));
            sp_utf8_to_macroman(ly->name, mbuf, sizeof(mbuf));
            clipped(10, kLTabH + 18, s_props_w - 20, mbuf);
            font(9, normal, fg);
            snprintf(buf, sizeof(buf), "Type: %s", kind_str);
            label(10, kLTabH + 38, buf);
            snprintf(buf, sizeof(buf), "Blend: %s", ly->blend_mode);
            clipped(10, kLTabH + 56, s_props_w - 20, buf);
            snprintf(buf, sizeof(buf), "Opacity: %u%%  Fill: %u%%",
                     (unsigned)ly->opacity_pct, (unsigned)ly->fill_opacity_pct);
            label(10, kLTabH + 74, buf);
            snprintf(buf, sizeof(buf), "Mask: %s",
                     ly->has_mask ? (ly->mask_enabled ? "Enabled" : "Disabled") : "None");
            label(10, kLTabH + 92, buf);
            snprintf(buf, sizeof(buf), "Doc: %ux%u px",
                     (unsigned)st->doc_w, (unsigned)st->doc_h);
            label(10, kLTabH + 110, buf);
            if (ctx_btn && s_props_h >= kLTabH + 144) {
                bevel(10, kLTabH + 122, s_props_w - 20, 20, bg, 0);
                color(fg);
                font(9, bold, fg);
                clipped(18, kLTabH + 135, s_props_w - 36, (char *)ctx_btn);
            }
        } else {
            label(10, kLTabH + 28, "No active layer.");
        }
    } else if (ptab == 1) {
        int ay = kLTabH + 8;
        for (i = 0; i < 7; ++i) {
            bevel(10, ay, s_props_w - 20, 17, paper, 0);
            color(fg);
            font(9, normal, fg);
            clipped(16, ay + 12, s_props_w - 32, (char *)kAdjLabels[i]);
            ay += 20;
        }
    } else {
        int bx = 10;
        font(9, normal, fg);
        snprintf(buf, sizeof(buf), "Size: %d px", st->brush_size);
        label(10, kLTabH + 22, buf);
        snprintf(buf, sizeof(buf), "Hardness: %d%%", st->brush_hardness);
        label(10, kLTabH + 40, buf);
        snprintf(buf, sizeof(buf), "Opacity: %d%%", st->brush_opacity);
        label(10, kLTabH + 58, buf);
        snprintf(buf, sizeof(buf), "Flow: %d%%", st->brush_flow);
        label(10, kLTabH + 76, buf);
        label(10, kLTabH + 98, "Quick Size:");
        for (i = 0; i < 5; ++i) {
            int act = (st->brush_size == kBrushSizes[i]);
            bevel(bx, kLTabH + 106, 32, 20, act ? labSelection(0) : bg, act ? 1 : 0);
            color(act ? labSelection(1) : fg);
            snprintf(buf, sizeof(buf), "%d", kBrushSizes[i]);
            label(bx + 8, kLTabH + 120, buf);
            bx += 35;
        }
        color(fg);
    }
    ForeColor(blackColor);
    BackColor(whiteColor);
}

void sp_layers_ui_cancel_rename_mac(SpAppState *st)
{
    if (s_rename_te) {
        TEDispose(s_rename_te);
        s_rename_te = NULL;
    }
    s_rename_layer_id = 0u;
    if (st) sp_state_cancel_layer_rename(st);
    sp_layers_ui_refresh_mac();
}

static void begin_inline_rename_mac(SpAppState *st, int layer_idx, int row_y)
{
    char mbuf[SP_LAYER_NAME_MAX];
    int list_right = s_layers_w - SP_LAYERS_LIST_RIGHT_PAD;
    GrafPtr saved;
    if (!s_layers_win || !st || layer_idx < 0 || (uint32_t)layer_idx >= st->layer_count) return;
    if (!sp_state_begin_layer_rename(st, (uint32_t)layer_idx)) return;
    if (s_rename_te) {
        TEDispose(s_rename_te);
        s_rename_te = NULL;
    }
    s_rename_layer_id = st->layers[layer_idx].id;
    SetRect(&s_rename_rect,
            (short)(SP_LAYERS_LIST_LEFT + SP_LAYERS_EYE_COL_W + kLThumbSz + 6),
            (short)(row_y + 2),
            (short)(list_right - 6),
            (short)(row_y + kLRowH - 3));
    GetPort(&saved);
    SetPort(s_layers_win);
    s_rename_te = TENew(&s_rename_rect, &s_rename_rect);
    if (s_rename_te) {
        sp_utf8_to_macroman(st->layers[layer_idx].name, mbuf, sizeof(mbuf));
        TESetText((Ptr)mbuf, (long)strlen(mbuf), s_rename_te);
        TESetSelect(0, (long)strlen(mbuf), s_rename_te);
        TEActivate(s_rename_te);
    }
    SetPort(saved);
    sp_layers_ui_refresh_mac();
}

int sp_layers_ui_handle_rename_key_mac(SpAppState *st, int ch,
                                       const SpLayersCallbacks *cb)
{
    if (!st || !st->rename_active) return 0;
    if (ch == 27) {
        sp_layers_ui_cancel_rename_mac(st);
        return 1;
    }
    if (ch == 13 || ch == 3) {
        char new_name[SP_LAYER_NAME_MAX];
        uint64_t target_id = s_rename_layer_id;
        int found_idx = -1;
        uint32_t i;
        new_name[0] = '\0';
        if (s_rename_te) {
            long n = (*s_rename_te)->teLength;
            Handle h = (*s_rename_te)->hText;
            if (n >= (long)sizeof(new_name)) n = (long)sizeof(new_name) - 1;
            if (h && n > 0) {
                memcpy(new_name, *h, (size_t)n);
                new_name[n] = '\0';
            }
            TEDispose(s_rename_te);
            s_rename_te = NULL;
        }
        s_rename_layer_id = 0u;
        if (target_id != 0u) {
            for (i = 0u; i < st->layer_count; ++i) {
                if (st->layers[i].id == target_id) { found_idx = (int)i; break; }
            }
        }
        if (found_idx >= 0 && new_name[0] != '\0') {
            st->rename_layer_idx = found_idx;
            if (sp_state_commit_layer_rename(st, new_name)) {
                if (cb && cb->on_rename) {
                    cb->on_rename(cb->user, target_id, new_name);
                }
            } else {
                sp_state_cancel_layer_rename(st);
            }
        } else {
            sp_state_cancel_layer_rename(st);
        }
        sp_layers_ui_refresh_mac();
        return 1;
    }
    if (s_rename_te && s_layers_win) {
        GrafPtr saved;
        GetPort(&saved);
        SetPort(s_layers_win);
        TEKey((char)ch, s_rename_te);
        InvalRect(&s_rename_rect);
        SetPort(saved);
        return 1;
    }
    return 0;
}

void sp_layers_ui_click_layers_mac(SpAppState *st, Point local,
                                   const SpLayersCallbacks *cb)
{
    ControlHandle ctrl = NULL;
    int row = 0, is_eye = 0, fcmd = 0, mask_li = -1;
    static const char *const kChanKeys[6] = {"rgb", "r", "g", "b", "a", "mask"};

    if (!s_layers_win || !st || !cb) return;
    SetPort(s_layers_win);

    if (local.v >= 0 && local.v < kLTabH) {
        int tw = s_layers_w / 3;
        int new_tab = local.h / tw;
        if (new_tab < 0) new_tab = 0;
        if (new_tab > 2) new_tab = 2;
        if (st->rename_active) sp_layers_ui_cancel_rename_mac(st);
        if (sp_state_set_dock_tab(st, SP_DOCK_LAYERS, (uint32_t)new_tab)) {
            sp_layers_ui_sync_mac(st);
            sp_layers_ui_refresh_mac();
        }
        return;
    }

    if (st->dock_active_tab[SP_DOCK_LAYERS] == 1u) {
        int cy = kLTabH + 14;
        int ci;
        for (ci = 0; ci < 6; ++ci) {
            if (local.h >= 10 && local.h < s_layers_w - 10 &&
                local.v >= cy && local.v < cy + 22) {
                s_active_channel_idx = ci;
                sp_layers_ui_refresh_mac();
                if (cb->on_channel) cb->on_channel(cb->user, kChanKeys[ci]);
                return;
            }
            cy += 26;
        }
        return;
    }
    if (st->dock_active_tab[SP_DOCK_LAYERS] == 2u) {
        static const int kPathCmds[4] = {
            SP_CMD_PATH_FILL,
            SP_CMD_PATH_STROKE,
            SP_CMD_PATH_TO_SELECTION,
            SP_CMD_PATH_CLEAR
        };
        int pi;
        for (pi = 0; pi < 4; ++pi) {
            Rect br;
            path_btn_rect(pi, &br);
            if (PtInRect(local, &br)) {
                if (cb->on_cmd) cb->on_cmd(cb->user, kPathCmds[pi]);
                return;
            }
        }
        return;
    }

    if (st->rename_active && s_rename_te && PtInRect(local, &s_rename_rect)) {
        TEClick(local, false, s_rename_te);
        return;
    }
    if (st->rename_active) {
        sp_layers_ui_cancel_rename_mac(st);
    }

    if (FindControl(local, s_layers_win, &ctrl) && ctrl) {
        long ref = GetControlReference(ctrl);
        if (ref == 2) {
            ControlActionUPP upp = NewControlActionUPP(opacity_drag_action);
            RGBColor saved_bg;
            s_live_st = st;
            s_live_cb = cb;
            s_opacity_last_val = -1;
            theme_bg_push(&saved_bg);
            (void)TrackControl(ctrl, local, upp);
            theme_bg_pop(&saved_bg);
            if (upp) DisposeControlActionUPP(upp);
            s_live_st = NULL;
            s_live_cb = NULL;
            if (cb->on_opacity && st->selected_layer < st->layer_count) {
                cb->on_opacity(cb->user, st->layers[st->selected_layer].id,
                               (int)GetControlValue(ctrl), 1);
            }
            return;
        }
        if (ref == 1) {
            /* Ensure hierarchical popup menus 970/971 stay registered even after menu rebuilds. */
            Rect pr = (*ctrl)->contrlRect;
            Point gpt;
            RGBColor saved_bg;
            long sel;
            short mid, item;
            sp_layers_ui_ensure_menus_mac();
            if (!s_blend_menu) return;
            gpt.v = pr.top;
            gpt.h = pr.left;
            LocalToGlobal(&gpt);
            theme_bg_push(&saved_bg);
            HiliteControl(ctrl, 1);
            theme_bg_pop(&saved_bg);
            sp_state_modal_enter(st);
            sel = PopUpMenuSelect(s_blend_menu, gpt.v, gpt.h,
                                  (short)((s_blend_display_idx < 28 ? s_blend_display_idx : 28) + 1));
            sp_state_modal_exit(st);
            theme_bg_push(&saved_bg);
            HiliteControl(ctrl, 0);
            theme_bg_pop(&saved_bg);
            mid = (short)(sel >> 16);
            item = (short)(sel & 0xFFFF);
            if (cb->on_blend && st->selected_layer < st->layer_count && item > 0) {
                int bidx = -1;
                if (mid == 970 && item >= 1 && item <= 28) bidx = item - 1;
                else if (mid == 971 && item >= 1 && item <= 6) bidx = 28 + (item - 1);
                if (bidx >= 0 && (uint32_t)bidx < SP_BLEND_MODE_COUNT) {
                    s_blend_display_idx = bidx;
                    cb->on_blend(cb->user, st->layers[st->selected_layer].id,
                                 sp_blend_mode_key((uint32_t)bidx));
                    sp_layers_ui_sync_mac(st);
                    sp_layers_ui_refresh_mac();
                }
            }
            return;
        }
        if (ref == 3) {
            RGBColor saved_bg;
            short part;
            int vis_rows = sp_layers_visible_rows(kLListTop, s_layers_h - 30, kLRowH);
            int max_top = ((int)st->layer_count > vis_rows) ? ((int)st->layer_count - vis_rows) : 0;
            theme_bg_push(&saved_bg);
            part = TrackControl(ctrl, local, NULL);
            theme_bg_pop(&saved_bg);
            if (part == inUpButton) s_layers_scroll_top -= 1;
            else if (part == inDownButton) s_layers_scroll_top += 1;
            else if (part == inPageUp) s_layers_scroll_top -= vis_rows;
            else if (part == inPageDown) s_layers_scroll_top += vis_rows;
            else s_layers_scroll_top = (int)GetControlValue(ctrl);
            if (s_layers_scroll_top < 0) s_layers_scroll_top = 0;
            if (s_layers_scroll_top > max_top) s_layers_scroll_top = max_top;
            sp_layers_ui_sync_mac(st);
            sp_layers_ui_refresh_mac();
            return;
        }
    }

    if (sp_layers_hit_footer_btn(local.h, local.v, s_layers_h, &fcmd)) {
        if (cb->on_cmd) cb->on_cmd(cb->user, fcmd);
        return;
    }

    /* Clicking the [M]/[m] mask badge toggles that layer's mask enable state. */
    if (sp_layers_hit_mask_badge(local.h, local.v, s_layers_w, kLListTop + 1,
                                 kLRowH, s_layers_scroll_top, st, &mask_li) && mask_li >= 0) {
        st->selected_layer = (uint32_t)mask_li;
        sp_layers_ui_sync_mac(st);
        sp_layers_ui_refresh_mac();
        if (cb->on_cmd) cb->on_cmd(cb->user, SP_CMD_LAYER_MASK_TOGGLE);
        return;
    }

    if (sp_layers_hit_row(local.h, local.v, kLListTop + 1, kLRowH,
                          s_layers_scroll_top, st->layer_count, &row, &is_eye) && row >= 0) {
        if (is_eye) {
            if (cb->on_eye) cb->on_eye(cb->user, (uint32_t)row);
        } else {
            ULONGINT now = (ULONGINT)TickCount();
            int is_dbl = (row == s_last_row_click_idx &&
                          (uint32_t)(now - s_last_row_click_ticks) <= (uint32_t)GetDblTime());
            int drow_disp = (int)(st->layer_count - 1u) - row - s_layers_scroll_top;
            int row_y = kLListTop + 1 + drow_disp * kLRowH;
            s_last_row_click_idx = row;
            s_last_row_click_ticks = now;
            st->selected_layer = (uint32_t)row;
            if (is_dbl) {
                s_last_row_click_idx = -1;
                begin_inline_rename_mac(st, row, row_y);
                return;
            }
            /* Track vertical drag-to-reorder (>= 4 px threshold). */
            {
                Point cur = local;
                int dragged = 0;
                int last_target = row;
                uint64_t drag_lid = st->layers[row].id;
                while (StillDown()) {
                    GetMouse(&cur);
                    if (!dragged && (cur.v - local.v >= 4 || local.v - cur.v >= 4)) {
                        dragged = sp_state_begin_layer_drag(st, (uint32_t)row);
                    }
                    if (dragged) {
                        int drow_now = s_layers_scroll_top + (cur.v - (kLListTop + 1)) / kLRowH;
                        int li_now;
                        if (drow_now < 0) drow_now = 0;
                        if (drow_now >= (int)st->layer_count) drow_now = (int)st->layer_count - 1;
                        li_now = sp_layers_display_to_index(drow_now, st->layer_count);
                        if (li_now >= 0 && li_now != last_target) {
                            last_target = li_now;
                            (void)sp_state_update_layer_drag(st, li_now);
                            sp_layers_ui_paint_layers_mac(st);
                        }
                    }
                }
                if (dragged) {
                    int committed_idx = last_target;
                    if (sp_state_commit_layer_drag(st) && committed_idx != row) {
                        if (cb->on_reorder) {
                            cb->on_reorder(cb->user, drag_lid, (uint32_t)committed_idx);
                        }
                    } else {
                        sp_state_cancel_layer_drag(st);
                    }
                }
            }
            sp_layers_ui_sync_mac(st);
            sp_layers_ui_refresh_mac();
        }
    }
}

void sp_layers_ui_click_history_mac(SpAppState *st, Point local,
                                    const SpLayersCallbacks *cb)
{
    ControlHandle ctrl = NULL;
    int idx = 0;
    if (!s_hist_win || !st || !cb) return;
    SetPort(s_hist_win);
    if (local.v >= 0 && local.v < kLTabH) {
        int new_tab = (local.h < s_hist_w / 2) ? 0 : 1;
        if (sp_state_set_dock_tab(st, SP_DOCK_HISTORY, (uint32_t)new_tab)) {
            sp_layers_ui_sync_mac(st);
            sp_layers_ui_refresh_mac();
        }
        return;
    }
    if (st->dock_active_tab[SP_DOCK_HISTORY] == 1u) {
        if (s_action_ui) {
            static const int kActCmds[SHUI_ACT_BTN_COUNT] = {
                SP_CMD_ACTION_REC,
                SP_CMD_ACTION_STOP,
                SP_CMD_ACTION_PLAY,
                SP_CMD_ACTION_DEL,
                SP_CMD_ACTION_CLEAR
            };
            int bi = shui_action_list_hit_btn(6, kLTabH + 6,
                                              s_hist_w - 12, s_hist_h - kLTabH - 12,
                                              local.h, local.v);
            if (bi >= 0 && bi < SHUI_ACT_BTN_COUNT) {
                if (cb->on_cmd) cb->on_cmd(cb->user, kActCmds[bi]);
                return;
            }
            {
                int ri = shui_action_list_hit_row(s_action_ui, 6, kLTabH + 6,
                                                  s_hist_w - 12, s_hist_h - kLTabH - 12,
                                                  local.h, local.v);
                if (ri >= 0) {
                    s_action_ui->selected_idx = ri;
                    sp_layers_ui_refresh_mac();
                }
            }
        }
        return;
    }
    if (FindControl(local, s_hist_win, &ctrl) && ctrl) {
        RGBColor saved_bg;
        short part;
        int vis_rows = sp_layers_visible_rows(kHListTop, s_hist_h - 8, kHRowH);
        int max_top = ((int)st->history_len > vis_rows) ? ((int)st->history_len - vis_rows) : 0;
        theme_bg_push(&saved_bg);
        part = TrackControl(ctrl, local, NULL);
        theme_bg_pop(&saved_bg);
        if (part == inUpButton) s_hist_scroll_top -= 1;
        else if (part == inDownButton) s_hist_scroll_top += 1;
        else if (part == inPageUp) s_hist_scroll_top -= vis_rows;
        else if (part == inPageDown) s_hist_scroll_top += vis_rows;
        else s_hist_scroll_top = (int)GetControlValue(ctrl);
        if (s_hist_scroll_top < 0) s_hist_scroll_top = 0;
        if (s_hist_scroll_top > max_top) s_hist_scroll_top = max_top;
        sp_layers_ui_sync_mac(st);
        sp_layers_ui_refresh_mac();
        return;
    }
    if (sp_history_hit_row(local.h, local.v, kHListTop + 1, kHRowH,
                           s_hist_scroll_top, st->history_len, &idx)) {
        if (cb->on_history_jump && idx >= 0) {
            cb->on_history_jump(cb->user, (uint32_t)idx);
        }
    }
}

void sp_props_ui_click_mac(SpAppState *st, Point local,
                           const SpLayersCallbacks *cb)
{
    static const int kAdjCmds[7] = {
        SP_CMD_LAYER_ADJ_LEVELS,
        SP_CMD_LAYER_ADJ_CURVES,
        SP_CMD_LAYER_ADJ_HUESAT,
        SP_CMD_LAYER_ADJ_COLORBAL,
        SP_CMD_LAYER_ADJ_INVERT,
        SP_CMD_LAYER_ADJ_POSTERIZE,
        SP_CMD_LAYER_ADJ_THRESHOLD
    };
    static const int kBrushSizes[5] = {4, 8, 16, 32, 64};
    int ptab, i;
    if (!s_props_win || !st) return;
    if (local.v >= 0 && local.v < kLTabH) {
        int tw = s_props_w / 3;
        int new_tab = local.h / tw;
        if (new_tab < 0) new_tab = 0;
        if (new_tab > 2) new_tab = 2;
        if (sp_state_set_dock_tab(st, SP_DOCK_PROPS, (uint32_t)new_tab)) {
            sp_props_ui_refresh_mac();
        }
        return;
    }
    ptab = (int)st->dock_active_tab[SP_DOCK_PROPS];
    if (ptab == 0) {
        if (st->doc_loaded && st->selected_layer < st->layer_count &&
            local.h >= 10 && local.h < s_props_w - 10 &&
            local.v >= kLTabH + 122 && local.v < kLTabH + 142 &&
            cb && cb->on_cmd) {
            const SpLayer *ly = &st->layers[st->selected_layer];
            if (ly->is_adjustment) {
                cb->on_cmd(cb->user, SP_CMD_LAYER_EDIT_ADJ);
            } else if (ly->is_text) {
                cb->on_cmd(cb->user, SP_CMD_LAYER_EDIT_TEXT);
            } else if (ly->is_shape) {
                cb->on_cmd(cb->user, SP_CMD_LAYER_RASTERIZE);
            }
        }
        return;
    }
    if (ptab == 1) {
        int ay = kLTabH + 8;
        for (i = 0; i < 7; ++i) {
            if (local.h >= 10 && local.h < s_props_w - 10 &&
                local.v >= ay && local.v < ay + 17) {
                if (cb && cb->on_cmd) cb->on_cmd(cb->user, kAdjCmds[i]);
                return;
            }
            ay += 20;
        }
    } else if (ptab == 2) {
        int bx = 10;
        for (i = 0; i < 5; ++i) {
            if (local.h >= bx && local.h < bx + 32 &&
                local.v >= kLTabH + 106 && local.v < kLTabH + 126) {
                st->brush_size = kBrushSizes[i];
                sp_props_ui_refresh_mac();
                return;
            }
            bx += 35;
        }
    }
}

#endif /* !SP_HOST_TEST */
