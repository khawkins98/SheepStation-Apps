#include "sp_shell.h"

#if !defined(SP_HOST_TEST)
#include "LabKit.h"
#include "LabSave.h"
#include "Platinum.h"
#include "shui_dock.h"
#include <stdio.h>

static SpShellConfig s_cfg;
static SpDocWindow   s_docs[SP_DOCWIN_MAX_DOCS];
static SpDocWindow  *s_active_doc = NULL;
static int           s_active_idx = -1;
static uint32_t      s_active_seq = 1u;
static int           s_done = 0;
static int           s_registered = 0;
static int           s_suspended = 0;
/* Order: tools, options, layers, history, color, info, props */
static int           s_palette_vis[7] = {1, 1, 1, 0, 0, 0, 0};
static int           s_saved_vis[7] = {0, 0, 0, 0, 0, 0, 0};
static WindowPtr     s_doctab_win = NULL;
static WindowPtr     s_taskbar_win = NULL;
static int           s_doctab_shown = 0;
static int           s_taskbar_shown = 0;
static int           s_doctab_w = 400;
static int           s_doctab_h = 20;
static int           s_taskbar_w = 380;
static int           s_taskbar_h = 24;
static ShuiDocTabStrip s_doctab_strip;
static int           s_tb_cmds[6];
static const char   *s_tb_labels[6];
static int           s_tb_count = 0;
static int           s_space_down = 0;
static int           s_last_cursor_dx = -999999;
static int           s_last_cursor_dy = -999999;
static AEEventHandlerUPP s_ae_handler = NULL;
static AEEventHandlerUPP s_ae_odoc_handler = NULL;

static int count_open_docs(void)
{
    uint32_t i;
    int n = 0;
    for (i = 0; i < SP_DOCWIN_MAX_DOCS; ++i) {
        if (s_docs[i].active) n++;
    }
    return n;
}

static void sync_doctab_strip(void)
{
    ShuiRect br;
    uint32_t i;
    br.x = 0; br.y = 0; br.w = (int16_t)s_doctab_w; br.h = (int16_t)s_doctab_h;
    shui_doctabs_init(&s_doctab_strip, br, (int)SP_DOCWIN_MAX_DOCS, 1, 1);
    s_doctab_strip.active_slot = -1;
    for (i = 0; i < SP_DOCWIN_MAX_DOCS; ++i) {
        if (s_docs[i].active) {
            SpAppState *dst = s_cfg.on_doc_state ? s_cfg.on_doc_state(s_cfg.user, i) : s_cfg.state;
            s_doctab_strip.slots[i].occupied = 1u;
            s_doctab_strip.slots[i].doc_handle = (uint32_t)(i + 1u);
            s_doctab_strip.slots[i].dirty = (uint8_t)(dst && dst->dirty ? 1u : 0u);
            snprintf(s_doctab_strip.slots[i].title,
                     sizeof(s_doctab_strip.slots[i].title), "%s",
                     s_docs[i].doc_title[0] ? s_docs[i].doc_title : "Untitled");
            if ((int)i == s_active_idx) s_doctab_strip.active_slot = (int)i;
        }
    }
}

static void build_taskbar_items(const SpAppState *st)
{
    s_tb_count = 0;
    if (!st || !st->doc_loaded) return;
    if (st->has_selection) {
        s_tb_labels[s_tb_count] = "Invert";    s_tb_cmds[s_tb_count++] = SP_CMD_SELECT_INVERT;
        s_tb_labels[s_tb_count] = "Feather";   s_tb_cmds[s_tb_count++] = SP_CMD_SELECT_FEATHER;
        s_tb_labels[s_tb_count] = "Deselect";  s_tb_cmds[s_tb_count++] = SP_CMD_SELECT_NONE;
        s_tb_labels[s_tb_count] = "Crop";      s_tb_cmds[s_tb_count++] = SP_CMD_DOC_CROP;
        s_tb_labels[s_tb_count] = "Save Copy"; s_tb_cmds[s_tb_count++] = SP_CMD_SAVE_COPY;
    } else if (st->selected_layer < st->layer_count && st->layers[st->selected_layer].is_text) {
        s_tb_labels[s_tb_count] = "Edit Text"; s_tb_cmds[s_tb_count++] = SP_CMD_TYPE_EDIT_LAYER;
        s_tb_labels[s_tb_count] = "Rasterize"; s_tb_cmds[s_tb_count++] = SP_CMD_TYPE_RASTERIZE;
        s_tb_labels[s_tb_count] = "New Layer"; s_tb_cmds[s_tb_count++] = SP_CMD_LAYER_NEW;
        s_tb_labels[s_tb_count] = "Save Copy"; s_tb_cmds[s_tb_count++] = SP_CMD_SAVE_COPY;
    } else {
        s_tb_labels[s_tb_count] = "Select All"; s_tb_cmds[s_tb_count++] = SP_CMD_SELECT_ALL;
        s_tb_labels[s_tb_count] = "Crop";       s_tb_cmds[s_tb_count++] = SP_CMD_DOC_CROP;
        s_tb_labels[s_tb_count] = "Levels...";  s_tb_cmds[s_tb_count++] = SP_CMD_LAYER_ADJ_LEVELS;
        s_tb_labels[s_tb_count] = "New Layer";  s_tb_cmds[s_tb_count++] = SP_CMD_LAYER_NEW;
        s_tb_labels[s_tb_count] = "Save Copy";  s_tb_cmds[s_tb_count++] = SP_CMD_SAVE_COPY;
    }
}

static void draw_taskbar_mac(void)
{
    ShuiRect br;
    unsigned long bg = LabSurface();
    unsigned long fg = LabText();
    int i;
    if (!s_taskbar_win) return;
    build_taskbar_items(s_cfg.state);
    br.x = 0; br.y = 0; br.w = (int16_t)s_taskbar_w; br.h = (int16_t)s_taskbar_h;
    boxFill(0, 0, s_taskbar_w, s_taskbar_h, bg);
    bevel(0, 0, s_taskbar_w, s_taskbar_h, bg, 0);
    color(fg);
    font(9, normal, fg);
    for (i = 0; i < s_tb_count; ++i) {
        ShuiRect ir = shui_taskbar_item_rect(br, i, s_tb_count);
        bevel(ir.x, ir.y, ir.w, ir.h, paper, 0);
        color(fg);
        clipped(ir.x + 6, ir.y + (ir.h / 2) + 3, ir.w - 10, (char *)s_tb_labels[i]);
    }
    ForeColor(blackColor);
    BackColor(whiteColor);
}

static int is_floating_palette_win(WindowPtr w)
{
    if (!w) return 0;
    return (w == sp_tools_ui_tools_win() ||
            w == sp_tools_ui_options_win() ||
            w == sp_layers_ui_layers_win() ||
            w == sp_layers_ui_history_win() ||
            w == sp_props_ui_win() ||
            w == sp_color_ui_win() ||
            w == sp_info_ui_win());
}

static WindowPeek get_window_list_mac(void)
{
    /* Volatile address variable prevents GCC 16 -Werror=array-bounds on Classic low-mem 0x09D6. */
    volatile uintptr_t lm_addr = 0x09D6u;
    return *(WindowPeek *)lm_addr;
}

static WindowPtr front_non_floating_win_mac(void)
{
    WindowPeek wp;
    for (wp = get_window_list_mac(); wp != NULL; wp = wp->nextWindow) {
        if (wp->visible && !is_floating_palette_win((WindowPtr)wp)) {
            return (WindowPtr)wp;
        }
    }
    return NULL;
}

static void keep_chrome_bars_behind_active_doc(void)
{
    WindowPtr anchor;
    if (!s_active_doc || !s_active_doc->window) return;
    anchor = s_active_doc->window;
    if (s_doctab_win && s_doctab_shown) {
        if ((WindowPtr)((WindowPeek)anchor)->nextWindow != s_doctab_win) {
            SendBehind(s_doctab_win, anchor);
        }
        anchor = s_doctab_win;
    }
    if (s_taskbar_win && s_taskbar_shown) {
        if ((WindowPtr)((WindowPeek)anchor)->nextWindow != s_taskbar_win) {
            SendBehind(s_taskbar_win, anchor);
        }
    }
}

void sp_shell_ensure_doc_hilite_mac(void)
{
    WindowPtr front_doc;
    int is_hilited;
    uint32_t i;
    if (s_suspended || (s_cfg.state && s_cfg.state->in_modal)) return;
    if (!s_active_doc || !s_active_doc->window) return;
    if (!((WindowPeek)s_active_doc->window)->visible) return;
    keep_chrome_bars_behind_active_doc();
    front_doc = front_non_floating_win_mac();
    is_hilited = (((WindowPeek)s_active_doc->window)->hilited != 0);
    if (front_doc != s_active_doc->window) {
        SelectWindow(s_active_doc->window);
        keep_chrome_bars_behind_active_doc();
    }
    if (!is_hilited || front_doc != s_active_doc->window) {
        sp_docwin_set_active_chrome_mac(s_active_doc, 1);
    }
    for (i = 0; i < SP_DOCWIN_MAX_DOCS; ++i) {
        if ((int)i != s_active_idx && s_docs[i].active && s_docs[i].window &&
            ((WindowPeek)s_docs[i].window)->hilited != 0) {
            sp_docwin_set_active_chrome_mac(&s_docs[i], 0);
        }
    }
}

static void sync_chrome_bars_vis(void)
{
    int has_docs = (count_open_docs() >= 1 && s_active_doc && s_active_doc->window);
    int in_modal = (s_cfg.state && s_cfg.state->in_modal);
    int show_tabs = (!s_suspended && s_cfg.state && s_cfg.state->doc_tabs_visible &&
                     has_docs);
    int show_tb = (!s_suspended && s_cfg.state && s_cfg.state->task_bar_visible &&
                   has_docs && s_cfg.state->doc_loaded);
    if (s_doctab_win) {
        if (show_tabs) {
            Rect r;
            GrafPtr saved;
            sync_doctab_strip();
            if (!s_doctab_shown) {
                if (!in_modal) {
                    SendBehind(s_doctab_win, s_active_doc->window);
                }
                ShowWindow(s_doctab_win);
                s_doctab_shown = 1;
            }
            GetPort(&saved);
            SetPort(s_doctab_win);
            SetRect(&r, 0, 0, (short)s_doctab_w, (short)s_doctab_h);
            InvalRect(&r);
            SetPort(saved);
        } else if (s_doctab_shown) {
            HideWindow(s_doctab_win);
            s_doctab_shown = 0;
        }
    }
    if (s_taskbar_win) {
        if (show_tb) {
            Rect r;
            GrafPtr saved;
            if (!s_taskbar_shown) {
                if (!in_modal) {
                    WindowPtr anchor = (s_doctab_win && s_doctab_shown)
                                           ? s_doctab_win
                                           : s_active_doc->window;
                    SendBehind(s_taskbar_win, anchor);
                }
                ShowWindow(s_taskbar_win);
                s_taskbar_shown = 1;
            }
            GetPort(&saved);
            SetPort(s_taskbar_win);
            SetRect(&r, 0, 0, (short)s_taskbar_w, (short)s_taskbar_h);
            InvalRect(&r);
            SetPort(saved);
        } else if (s_taskbar_shown) {
            HideWindow(s_taskbar_win);
            s_taskbar_shown = 0;
        }
    }
    if (!in_modal && has_docs && !s_suspended) {
        keep_chrome_bars_behind_active_doc();
    }
}

static pascal OSErr shell_ae_handler(const AppleEvent *ev, AppleEvent *reply, long mode)
{
    (void)ev;
    (void)reply;
    if (mode) {
        if (s_cfg.on_may_close && !s_cfg.on_may_close(s_cfg.user, 0)) {
            return userCanceledErr;
        }
        s_done = 1;
    }
    return noErr;
}

static pascal OSErr shell_ae_odoc_handler(const AppleEvent *ev, AppleEvent *reply, long refcon)
{
    AEDescList list;
    long count = 0;
    long i;
    OSErr err;
    (void)reply;
    (void)refcon;
    if (!ev || !s_cfg.on_open_doc) return noErr;
    memset(&list, 0, sizeof(list));
    err = AEGetParamDesc((AppleEvent *)ev, keyDirectObject, typeAEList, &list);
    if (err != noErr) {
        if (list.dataHandle) AEDisposeDesc(&list);
        return err;
    }
    err = AECountItems(&list, &count);
    if (err == noErr && count > 0) {
        /* Open first file (or up to remaining doc slots) safely via FSSpec. */
        long limit = (count > 1) ? 1 : count;
        for (i = 1; i <= limit; ++i) {
            AEKeyword kw = 0;
            DescType actual = 0;
            FSSpec spec;
            Size got = 0;
            memset(&spec, 0, sizeof(spec));
            if (AEGetNthPtr(&list, i, typeFSS, &kw, &actual,
                            (Ptr)&spec, (Size)sizeof(spec), &got) == noErr &&
                actual == typeFSS && got == (Size)sizeof(spec) && spec.name[0] <= 63) {
                s_cfg.on_open_doc(s_cfg.user, &spec);
            }
        }
    }
    if (list.dataHandle) AEDisposeDesc(&list);
    return noErr;
}

SpDocWindow *sp_shell_active_doc_mac(void)
{
    return s_active_doc;
}

int sp_shell_active_doc_idx_mac(void)
{
    return s_active_idx;
}

SpDocWindow *sp_shell_doc_slot_mac(uint32_t idx)
{
    return (idx < SP_DOCWIN_MAX_DOCS) ? &s_docs[idx] : NULL;
}

void sp_shell_set_state_mac(SpAppState *st)
{
    if (st) s_cfg.state = st;
}

static int find_doc_slot_by_win(WindowPtr w)
{
    uint32_t i;
    if (!w) return -1;
    for (i = 0; i < SP_DOCWIN_MAX_DOCS; ++i) {
        if (s_docs[i].active && s_docs[i].window == w) return (int)i;
    }
    return -1;
}

uint32_t sp_shell_list_open_docs_mac(const char *out_titles[SP_DOCWIN_MAX_DOCS],
                                     int out_slots[SP_DOCWIN_MAX_DOCS])
{
    uint32_t i, count = 0u;
    for (i = 0; i < SP_DOCWIN_MAX_DOCS; ++i) {
        if (s_docs[i].active) {
            if (out_titles) out_titles[count] = s_docs[i].doc_title;
            if (out_slots) out_slots[count] = (int)i;
            count++;
        }
    }
    return count;
}

void sp_shell_activate_doc_mac(uint32_t idx)
{
    uint32_t i;
    if (idx >= SP_DOCWIN_MAX_DOCS || !s_docs[idx].active) return;
    for (i = 0; i < SP_DOCWIN_MAX_DOCS; ++i) {
        if (i != idx && s_docs[i].active && s_docs[i].window) {
            sp_docwin_set_active_chrome_mac(&s_docs[i], 0);
        }
    }
    s_active_idx = (int)idx;
    s_active_doc = &s_docs[idx];
    s_active_doc->last_active_seq = ++s_active_seq;
    sp_docwin_ensure_gworld_budget_mac(s_docs, SP_DOCWIN_MAX_DOCS, idx);
    if (s_active_doc->window) {
        sp_shell_ensure_doc_hilite_mac();
        SetPort(s_active_doc->window);
    }
    if (s_cfg.on_doc_activated) {
        s_cfg.on_doc_activated(s_cfg.user, idx);
    }
    sp_shell_refresh_all_mac();
}

int sp_shell_open_doc_slot_mac(const char *title, const SpLayout *layout)
{
    uint32_t i;
    int slot = -1;
    int stagger;
    if (!layout) return -1;
    for (i = 0; i < SP_DOCWIN_MAX_DOCS; ++i) {
        if (!s_docs[i].active) { slot = (int)i; break; }
    }
    if (slot < 0) return -1;
    stagger = slot * 16;
    if (!sp_docwin_create_mac_stagger(&s_docs[slot], title, layout, stagger)) {
        return -1;
    }
    s_docs[slot].last_active_seq = ++s_active_seq;
    sp_docwin_ensure_gworld_budget_mac(s_docs, SP_DOCWIN_MAX_DOCS, (uint32_t)slot);
    if (s_docs[slot].window) {
        ShowWindow(s_docs[slot].window);
    }
    sp_shell_activate_doc_mac((uint32_t)slot);
    return slot;
}

void sp_shell_close_doc_slot_mac(uint32_t idx)
{
    uint32_t i;
    int next = -1;
    uint32_t best_seq = 0u;
    if (idx >= SP_DOCWIN_MAX_DOCS || !s_docs[idx].active) return;
    if (s_cfg.state && s_cfg.state->rename_active) {
        sp_layers_ui_cancel_rename_mac(s_cfg.state);
    }
    /* Hide chrome bars before disposing the last document window so Mac OS never
       activates an empty plainDBox bar (title='') and bounces focus with Finder. */
    if (count_open_docs() <= 1) {
        if (s_doctab_win && s_doctab_shown) {
            HideWindow(s_doctab_win);
            s_doctab_shown = 0;
        }
        if (s_taskbar_win && s_taskbar_shown) {
            HideWindow(s_taskbar_win);
            s_taskbar_shown = 0;
        }
    }
    sp_docwin_dispose_mac(&s_docs[idx]);
    for (i = 0; i < SP_DOCWIN_MAX_DOCS; ++i) {
        if (s_docs[i].active && (next < 0 || s_docs[i].last_active_seq > best_seq)) {
            next = (int)i;
            best_seq = s_docs[i].last_active_seq;
        }
    }
    if (next >= 0) {
        sp_shell_activate_doc_mac((uint32_t)next);
    } else {
        s_active_idx = -1;
        s_active_doc = NULL;
        sync_chrome_bars_vis();
        sp_shell_sync_menus_mac();
        sp_layers_ui_sync_mac(s_cfg.state);
        sp_layers_ui_refresh_mac();
        sp_info_ui_refresh_mac(s_cfg.state);
    }
}

void sp_shell_request_quit_mac(void)
{
    s_done = 1;
}

void sp_shell_sync_palette_flags_mac(SpAppState *st)
{
    if (!st) return;
    st->tools_palette_open = s_palette_vis[0];
    st->options_palette_open = s_palette_vis[1];
    st->layers_palette_open = s_palette_vis[2];
    st->history_palette_open = s_palette_vis[3];
    st->color_palette_open = s_palette_vis[4];
    st->info_palette_open = s_palette_vis[5];
    st->dock_group_open[SP_DOCK_COLOR]   = (uint8_t)s_palette_vis[4];
    st->dock_group_open[SP_DOCK_PROPS]   = (uint8_t)s_palette_vis[6];
    st->dock_group_open[SP_DOCK_LAYERS]  = (uint8_t)s_palette_vis[2];
    st->dock_group_open[SP_DOCK_HISTORY] = (uint8_t)s_palette_vis[3];
    st->dock_group_open[SP_DOCK_NAV]     = (uint8_t)s_palette_vis[5];
}

void sp_shell_sync_menus_mac(void)
{
    int ready = s_cfg.engine_ready ? s_cfg.engine_ready(s_cfg.user) : 0;
    sp_shell_sync_palette_flags_mac(s_cfg.state);
    sp_menus_sync_mac_ex(s_cfg.menu_model, s_cfg.state, ready, s_cfg.schema, s_active_idx);
}

void sp_shell_refresh_all_mac(void)
{
    sp_shell_sync_menus_mac();
    if (s_active_doc) {
        if (s_cfg.state) {
            sp_docwin_set_rulers_mac(s_active_doc, s_cfg.state, s_cfg.state->rulers_visible);
            s_cfg.state->crop_live_active = s_active_doc->crop.active;
            if (s_active_doc->crop.active) {
                s_cfg.state->crop_live_w = s_active_doc->crop.x1 - s_active_doc->crop.x0;
                s_cfg.state->crop_live_h = s_active_doc->crop.y1 - s_active_doc->crop.y0;
            }
            if (s_active_doc->sel_outline.has_selection) {
                s_cfg.state->sel_bounds_w = (int)(s_active_doc->sel_outline.bounds[2] -
                                                  s_active_doc->sel_outline.bounds[0]);
                s_cfg.state->sel_bounds_h = (int)(s_active_doc->sel_outline.bounds[3] -
                                                  s_active_doc->sel_outline.bounds[1]);
                if (s_cfg.state->sel_bounds_w < 0) s_cfg.state->sel_bounds_w = 0;
                if (s_cfg.state->sel_bounds_h < 0) s_cfg.state->sel_bounds_h = 0;
            } else {
                s_cfg.state->sel_bounds_w = 0;
                s_cfg.state->sel_bounds_h = 0;
            }
        }
        sp_docwin_inval_canvas_mac(s_active_doc);
        sp_docwin_inval_rulers_mac(s_active_doc);
        sp_docwin_inval_status_mac(s_active_doc);
    }
    sp_tools_ui_refresh_mac(s_cfg.state);
    sp_layers_ui_sync_mac(s_cfg.state);
    sp_layers_ui_refresh_mac();
    sp_props_ui_refresh_mac();
    sp_color_ui_refresh_mac(s_cfg.state);
    sp_info_ui_refresh_mac(s_cfg.state);
    if (s_cfg.state && s_cfg.state->info_dirty) {
        sp_state_clear_info_dirty(s_cfg.state);
    }
    sync_chrome_bars_vis();
    if (!s_suspended && (!s_cfg.state || !s_cfg.state->in_modal) &&
        s_active_doc && s_active_doc->window) {
        sp_shell_ensure_doc_hilite_mac();
    }
}

void sp_shell_set_palette_visible_mac(int palette_cmd_id, int visible)
{
    int v = visible ? 1 : 0;
    if (palette_cmd_id == SP_CMD_WIN_TOOLS) {
        s_palette_vis[0] = v;
        sp_tools_ui_show_tools_mac(v);
    } else if (palette_cmd_id == SP_CMD_WIN_OPTIONS) {
        s_palette_vis[1] = v;
        sp_tools_ui_show_options_mac(v);
    } else if (palette_cmd_id == SP_CMD_WIN_LAYERS || palette_cmd_id == SP_CMD_WIN_DOCK_LAYERS) {
        s_palette_vis[2] = v;
        if (!v && s_cfg.state && s_cfg.state->rename_active) {
            sp_layers_ui_cancel_rename_mac(s_cfg.state);
        }
        sp_layers_ui_show_layers_mac(v);
    } else if (palette_cmd_id == SP_CMD_WIN_HISTORY || palette_cmd_id == SP_CMD_WIN_DOCK_HISTORY) {
        s_palette_vis[3] = v;
        sp_layers_ui_show_history_mac(v);
    } else if (palette_cmd_id == SP_CMD_WIN_COLOR || palette_cmd_id == SP_CMD_WIN_DOCK_COLOR) {
        s_palette_vis[4] = v;
        sp_color_ui_show_mac(v);
    } else if (palette_cmd_id == SP_CMD_WIN_INFO || palette_cmd_id == SP_CMD_WIN_DOCK_NAV) {
        s_palette_vis[5] = v;
        sp_info_ui_show_mac(v);
    } else if (palette_cmd_id == SP_CMD_WIN_DOCK_PROPS) {
        s_palette_vis[6] = v;
        sp_props_ui_show_mac(v);
    }
    sp_shell_sync_palette_flags_mac(s_cfg.state);
    sp_shell_sync_menus_mac();
}

void sp_shell_reset_layout_mac(const SpLayout *layout)
{
    if (!layout || !s_cfg.state) return;
    if (s_active_doc && s_active_doc->window) {
        MoveWindow(s_active_doc->window, (short)layout->doc_x, (short)layout->doc_y, false);
        sp_docwin_resize_mac(s_active_doc, s_cfg.state, layout->doc_w, layout->doc_h);
    }
    if (sp_tools_ui_tools_win()) {
        MoveWindow(sp_tools_ui_tools_win(), (short)layout->tools_x, (short)layout->tools_y, false);
    }
    if (sp_tools_ui_options_win()) {
        MoveWindow(sp_tools_ui_options_win(), (short)layout->options_x, (short)layout->options_y, false);
    }
    if (sp_layers_ui_layers_win()) {
        MoveWindow(sp_layers_ui_layers_win(), (short)layout->layers_x, (short)layout->layers_y, false);
    }
    if (sp_layers_ui_history_win()) {
        MoveWindow(sp_layers_ui_history_win(), (short)layout->history_x, (short)layout->history_y, false);
    }
    if (sp_color_ui_win()) {
        MoveWindow(sp_color_ui_win(), (short)layout->color_x, (short)layout->color_y, false);
    }
    if (sp_info_ui_win()) {
        MoveWindow(sp_info_ui_win(), (short)layout->info_x, (short)layout->info_y, false);
    }
    if (sp_props_ui_win()) {
        MoveWindow(sp_props_ui_win(), (short)layout->dock_x[SP_DOCK_PROPS],
                   (short)layout->dock_y[SP_DOCK_PROPS], false);
    }
    sp_layers_ui_resize_mac(layout);
    if (s_cfg.state) {
        sp_layers_ui_sync_mac(s_cfg.state);
    }
    if (s_doctab_win && layout->doc_tab_w > 0 && layout->doc_tab_h > 0) {
        int tx = layout->doc_x;
        int ty = layout->doc_tab_y;
        Rect tr;
        GrafPtr saved;
        if (layout->tools_default_vis && tx < layout->tools_x + layout->tools_w + 4) {
            tx = layout->tools_x + layout->tools_w + 4;
        }
        s_doctab_w = layout->doc_tab_w;
        s_doctab_h = layout->doc_tab_h;
        MoveWindow(s_doctab_win, (short)tx, (short)ty, false);
        SizeWindow(s_doctab_win, (short)s_doctab_w, (short)s_doctab_h, true);
        GetPort(&saved);
        SetPort(s_doctab_win);
        SetRect(&tr, 0, 0, (short)s_doctab_w, (short)s_doctab_h);
        InvalRect(&tr);
        SetPort(saved);
    }
    if (s_taskbar_win && layout->task_bar_w > 0 && layout->task_bar_h > 0) {
        s_taskbar_w = layout->task_bar_w;
        s_taskbar_h = layout->task_bar_h;
        MoveWindow(s_taskbar_win, (short)layout->task_bar_x, (short)layout->task_bar_y, false);
        SizeWindow(s_taskbar_win, (short)s_taskbar_w, (short)s_taskbar_h, true);
    }
    sp_shell_set_palette_visible_mac(SP_CMD_WIN_TOOLS, layout->tools_default_vis);
    sp_shell_set_palette_visible_mac(SP_CMD_WIN_OPTIONS, layout->options_default_vis);
    sp_shell_set_palette_visible_mac(SP_CMD_WIN_LAYERS, layout->layers_default_vis);
    sp_shell_set_palette_visible_mac(SP_CMD_WIN_HISTORY, layout->history_default_vis);
    sp_shell_set_palette_visible_mac(SP_CMD_WIN_COLOR, layout->color_default_vis);
    sp_shell_set_palette_visible_mac(SP_CMD_WIN_INFO, layout->info_default_vis);
    sp_shell_set_palette_visible_mac(SP_CMD_WIN_DOCK_PROPS, layout->dock_default_vis[SP_DOCK_PROPS]);
    sp_shell_refresh_all_mac();
}

static int request_close_all_docs(int interactive)
{
    uint32_t i;
    for (i = 0; i < SP_DOCWIN_MAX_DOCS; ++i) {
        if (!s_docs[i].active) continue;
        if (s_cfg.on_may_close_doc) {
            if (!s_cfg.on_may_close_doc(s_cfg.user, i, interactive)) return 0;
        } else if (s_cfg.on_may_close) {
            if (!s_cfg.on_may_close(s_cfg.user, interactive)) return 0;
            break;
        }
    }
    return 1;
}

static void dispatch_shell_cmd(int cmd_id)
{
    if (cmd_id == 0) return;
    if (cmd_id == LabQuit) {
        if (request_close_all_docs(1)) s_done = 1;
        return;
    }
    if (cmd_id >= SP_CMD_WIN_DOC_BASE && cmd_id < SP_CMD_WIN_DOC_BASE + (int)SP_DOCWIN_MAX_DOCS) {
        sp_shell_activate_doc_mac((uint32_t)(cmd_id - SP_CMD_WIN_DOC_BASE));
        return;
    }
    if (cmd_id == SP_CMD_WIN_TOOLS && s_cfg.state) {
        sp_shell_set_palette_visible_mac(cmd_id, !s_cfg.state->tools_palette_open);
        return;
    }
    if (cmd_id == SP_CMD_WIN_OPTIONS && s_cfg.state) {
        sp_shell_set_palette_visible_mac(cmd_id, !s_cfg.state->options_palette_open);
        return;
    }
    if ((cmd_id == SP_CMD_WIN_LAYERS || cmd_id == SP_CMD_WIN_DOCK_LAYERS) && s_cfg.state) {
        sp_shell_set_palette_visible_mac(cmd_id, !s_cfg.state->layers_palette_open);
        return;
    }
    if ((cmd_id == SP_CMD_WIN_HISTORY || cmd_id == SP_CMD_WIN_DOCK_HISTORY) && s_cfg.state) {
        sp_shell_set_palette_visible_mac(cmd_id, !s_cfg.state->history_palette_open);
        return;
    }
    if ((cmd_id == SP_CMD_WIN_COLOR || cmd_id == SP_CMD_WIN_DOCK_COLOR) && s_cfg.state) {
        sp_shell_set_palette_visible_mac(cmd_id, !s_cfg.state->color_palette_open);
        return;
    }
    if ((cmd_id == SP_CMD_WIN_INFO || cmd_id == SP_CMD_WIN_DOCK_NAV) && s_cfg.state) {
        sp_shell_set_palette_visible_mac(cmd_id, !s_cfg.state->info_palette_open);
        return;
    }
    if (cmd_id == SP_CMD_WIN_DOCK_PROPS && s_cfg.state) {
        sp_shell_set_palette_visible_mac(cmd_id, !s_palette_vis[6]);
        return;
    }
    if (s_cfg.on_command) s_cfg.on_command(s_cfg.user, cmd_id);
}

static void tool_cmd_trampoline(void *user, int cmd_id)
{
    (void)user;
    dispatch_shell_cmd(cmd_id);
}

static void color_changed_trampoline(void *user)
{
    (void)user;
    sp_tools_ui_refresh_mac(s_cfg.state);
    if (s_cfg.on_color_changed) s_cfg.on_color_changed(s_cfg.user);
}

int sp_shell_init_mac(const SpShellConfig *cfg, const SpLayout *layout,
                      const char *doc_title)
{
    uint32_t i;
    if (!cfg || !cfg->state || !cfg->menu_model || !layout) return 0;
    s_cfg = *cfg;
    for (i = 0; i < SP_DOCWIN_MAX_DOCS; ++i) {
        memset(&s_docs[i], 0, sizeof(s_docs[i]));
    }

    InitGraf(&qd.thePort);
    InitFonts();
    InitWindows();
    InitMenus();
    TEInit();
    InitDialogs(NULL);
    InitCursor();

    s_registered = (RegisterAppearanceClient() == 0);
    InitFloatingWindows();

    sp_menus_install_mac(s_cfg.menu_model);
    if (!sp_docwin_create_mac(&s_docs[0], doc_title, layout)) {
        sp_menus_dispose_mac();
        if (s_registered) { UnregisterAppearanceClient(); s_registered = 0; }
        return 0;
    }
    s_active_idx = 0;
    s_active_doc = &s_docs[0];
    s_active_doc->last_active_seq = ++s_active_seq;
    s_palette_vis[0] = layout->tools_default_vis;
    s_palette_vis[1] = layout->options_default_vis;
    s_palette_vis[2] = layout->layers_default_vis;
    s_palette_vis[3] = layout->history_default_vis;
    s_palette_vis[4] = layout->color_default_vis;
    s_palette_vis[5] = layout->info_default_vis;
    s_palette_vis[6] = layout->dock_default_vis[SP_DOCK_PROPS];
    sp_shell_sync_palette_flags_mac(s_cfg.state);

    (void)sp_tools_ui_create_mac(layout);
    (void)sp_layers_ui_create_mac(layout);
    (void)sp_color_ui_create_mac(layout);
    (void)sp_info_ui_create_mac(layout);
    sp_info_ui_set_pan_cb_mac(s_cfg.on_pan_set, s_cfg.user);

    {
        Rect br;
        s_doctab_w = layout->doc_tab_w > 0 ? layout->doc_tab_w : 400;
        s_doctab_h = layout->doc_tab_h > 0 ? layout->doc_tab_h : 20;
        SetRect(&br, (short)layout->doc_tab_x, (short)layout->doc_tab_y,
                (short)(layout->doc_tab_x + s_doctab_w),
                (short)(layout->doc_tab_y + s_doctab_h));
        s_doctab_win = NewCWindow(NULL, &br, (ConstStr255Param)"\000", false,
                                  2 /* plainDBox */, s_active_doc->window, false, 0);
        if (s_doctab_win) {
            (void)SetThemeWindowBackground(s_doctab_win, kThemeBrushDialogBackgroundActive, true);
        }
        s_doctab_shown = 0;
        s_taskbar_w = layout->task_bar_w > 0 ? layout->task_bar_w : 380;
        s_taskbar_h = layout->task_bar_h > 0 ? layout->task_bar_h : 24;
        SetRect(&br, (short)layout->task_bar_x, (short)layout->task_bar_y,
                (short)(layout->task_bar_x + s_taskbar_w),
                (short)(layout->task_bar_y + s_taskbar_h));
        s_taskbar_win = NewCWindow(NULL, &br, (ConstStr255Param)"\000", false,
                                   2 /* plainDBox */, s_active_doc->window, false, 0);
        if (s_taskbar_win) {
            (void)SetThemeWindowBackground(s_taskbar_win, kThemeBrushDialogBackgroundActive, true);
        }
        s_taskbar_shown = 0;
    }
    ShowWindow(s_active_doc->window);
    sync_chrome_bars_vis();
    sp_shell_ensure_doc_hilite_mac();
    SetPort(s_active_doc->window);

    s_ae_handler = NewAEEventHandlerUPP(shell_ae_handler);
    if (s_ae_handler) {
        AEInstallEventHandler(kCoreEventClass, kAEOpenApplication, s_ae_handler, 0, false);
        AEInstallEventHandler(kCoreEventClass, kAEQuitApplication, s_ae_handler, 1, false);
    }
    s_ae_odoc_handler = NewAEEventHandlerUPP(shell_ae_odoc_handler);
    if (s_ae_odoc_handler) {
        AEInstallEventHandler(kCoreEventClass, kAEOpenDocuments, s_ae_odoc_handler, 0, false);
    }
    sp_shell_sync_menus_mac();
    return 1;
}

static void handle_suspend_resume(int resuming)
{
    uint32_t i;
    if (!s_cfg.state) return;
    if (!resuming && !s_suspended) {
        s_suspended = 1;
        s_saved_vis[0] = s_cfg.state->tools_palette_open;
        s_saved_vis[1] = s_cfg.state->options_palette_open;
        s_saved_vis[2] = s_cfg.state->layers_palette_open;
        s_saved_vis[3] = s_cfg.state->history_palette_open;
        s_saved_vis[4] = s_cfg.state->color_palette_open;
        s_saved_vis[5] = s_cfg.state->info_palette_open;
        s_saved_vis[6] = s_palette_vis[6];
        sp_tools_ui_show_tools_mac(0);
        sp_tools_ui_show_options_mac(0);
        sp_layers_ui_show_layers_mac(0);
        sp_layers_ui_show_history_mac(0);
        sp_props_ui_show_mac(0);
        sp_color_ui_show_mac(0);
        sp_info_ui_show_mac(0);
        sync_chrome_bars_vis();
        for (i = 0; i < SP_DOCWIN_MAX_DOCS; ++i) {
            if (s_docs[i].active && s_docs[i].window) {
                sp_docwin_set_active_chrome_mac(&s_docs[i], 0);
            }
        }
    } else if (resuming && s_suspended) {
        s_suspended = 0;
        if (s_saved_vis[0]) sp_tools_ui_show_tools_mac(1);
        if (s_saved_vis[1]) sp_tools_ui_show_options_mac(1);
        if (s_saved_vis[2]) sp_layers_ui_show_layers_mac(1);
        if (s_saved_vis[3]) sp_layers_ui_show_history_mac(1);
        if (s_saved_vis[6]) sp_props_ui_show_mac(1);
        if (s_saved_vis[4]) sp_color_ui_show_mac(1);
        if (s_saved_vis[5]) sp_info_ui_show_mac(1);
        sync_chrome_bars_vis();
        sp_shell_ensure_doc_hilite_mac();
        if (s_active_doc && s_active_doc->window) {
            sp_docwin_inval_status_mac(s_active_doc);
        }
    }
}

static void handle_mousedown(EventRecord *ev)
{
    WindowPtr hit = NULL;
    short part = FindWindow(ev->where, &hit);

    if (part == inMenuBar) {
        long choice;
        int cmd;
        sp_shell_sync_menus_mac();
        sp_state_modal_enter(s_cfg.state);
        choice = MenuSelect(ev->where);
        sp_state_modal_exit(s_cfg.state);
        HiliteMenu(0);
        cmd = sp_menus_resolve_choice_mac(s_cfg.menu_model, choice);
        dispatch_shell_cmd(cmd);
        return;
    }

    if (!hit) return;

    /* Clicking outside the Layers palette cancels any active inline layer rename. */
    if (s_cfg.state && s_cfg.state->rename_active && hit != sp_layers_ui_layers_win()) {
        sp_layers_ui_cancel_rename_mac(s_cfg.state);
    }

    /* Document Tab Strip & Contextual Task Bar clicks (never steal focus). */
    if (hit == s_doctab_win && part == inContent) {
        Point local = ev->where;
        int zone = SHUI_DOCTAB_HIT_NONE, slot;
        SetPort(hit);
        GlobalToLocal(&local);
        sync_doctab_strip();
        slot = shui_doctabs_hit_test(&s_doctab_strip, local.h, local.v, &zone);
        if (slot >= 0 && slot < (int)SP_DOCWIN_MAX_DOCS && s_docs[slot].active) {
            if (zone == SHUI_DOCTAB_HIT_CLOSE) {
                sp_shell_activate_doc_mac((uint32_t)slot);
                dispatch_shell_cmd(SP_CMD_CLOSE_DOC);
            } else if (zone == SHUI_DOCTAB_HIT_TAB) {
                sp_shell_activate_doc_mac((uint32_t)slot);
            }
        }
        if (s_active_doc && s_active_doc->window) SetPort(s_active_doc->window);
        return;
    }
    if (hit == s_taskbar_win && part == inContent) {
        Point local = ev->where;
        ShuiRect br;
        int i;
        SetPort(hit);
        GlobalToLocal(&local);
        build_taskbar_items(s_cfg.state);
        br.x = 0; br.y = 0; br.w = (int16_t)s_taskbar_w; br.h = (int16_t)s_taskbar_h;
        for (i = 0; i < s_tb_count; ++i) {
            ShuiRect ir = shui_taskbar_item_rect(br, i, s_tb_count);
            if (shui_rect_contains(ir, local.h, local.v)) {
                dispatch_shell_cmd(s_tb_cmds[i]);
                break;
            }
        }
        if (s_active_doc && s_active_doc->window) SetPort(s_active_doc->window);
        return;
    }

    /* Floating palette clicks. */
    if (hit == sp_tools_ui_tools_win() || hit == sp_tools_ui_options_win() ||
        hit == sp_layers_ui_layers_win() || hit == sp_layers_ui_history_win() ||
        hit == sp_props_ui_win() ||
        hit == sp_color_ui_win() || hit == sp_info_ui_win()) {
        if (part == inGoAway) {
            if (TrackGoAway(hit, ev->where)) {
                if (hit == sp_tools_ui_tools_win()) sp_shell_set_palette_visible_mac(SP_CMD_WIN_TOOLS, 0);
                else if (hit == sp_tools_ui_options_win()) sp_shell_set_palette_visible_mac(SP_CMD_WIN_OPTIONS, 0);
                else if (hit == sp_layers_ui_layers_win()) sp_shell_set_palette_visible_mac(SP_CMD_WIN_LAYERS, 0);
                else if (hit == sp_layers_ui_history_win()) sp_shell_set_palette_visible_mac(SP_CMD_WIN_HISTORY, 0);
                else if (hit == sp_props_ui_win()) sp_shell_set_palette_visible_mac(SP_CMD_WIN_DOCK_PROPS, 0);
                else if (hit == sp_color_ui_win()) sp_shell_set_palette_visible_mac(SP_CMD_WIN_COLOR, 0);
                else if (hit == sp_info_ui_win()) sp_shell_set_palette_visible_mac(SP_CMD_WIN_INFO, 0);
            }
            return;
        }
        if (part == inDrag) {
            Rect drag_r = qd.screenBits.bounds;
            drag_r.top += 20;
            DragWindow(hit, ev->where, &drag_r);
            return;
        }
        if (part == inContent) {
            Point local = ev->where;
            SetPort(hit);
            GlobalToLocal(&local);
            if (hit == sp_tools_ui_tools_win()) {
                sp_tools_ui_click_tools_ex_mac(s_cfg.state, local, (unsigned)ev->modifiers,
                                               tool_cmd_trampoline, NULL);
            } else if (hit == sp_tools_ui_options_win()) {
                sp_tools_ui_click_options_mac(s_cfg.state, local, tool_cmd_trampoline, NULL);
            } else if (hit == sp_layers_ui_layers_win()) {
                sp_layers_ui_click_layers_mac(s_cfg.state, local, &s_cfg.layers_cb);
            } else if (hit == sp_layers_ui_history_win()) {
                sp_layers_ui_click_history_mac(s_cfg.state, local, &s_cfg.layers_cb);
            } else if (hit == sp_props_ui_win()) {
                sp_props_ui_click_mac(s_cfg.state, local, &s_cfg.layers_cb);
            } else if (hit == sp_color_ui_win()) {
                sp_color_ui_click_mac(s_cfg.state, local, (unsigned)ev->modifiers,
                                      color_changed_trampoline, NULL);
            } else if (hit == sp_info_ui_win()) {
                sp_info_ui_click_mac(s_cfg.state, local,
                                     tool_cmd_trampoline, s_cfg.on_zoom_set, s_cfg.user);
            }
            if (s_active_doc && s_active_doc->window) SetPort(s_active_doc->window);
        }
        return;
    }

    {
        int dslot = find_doc_slot_by_win(hit);
        if (dslot < 0) return;
        if (dslot != s_active_idx) {
            sp_shell_activate_doc_mac((uint32_t)dslot);
            if (part != inGoAway && part != inDrag) return;
        } else {
            /* Single-doc or re-clicking active doc: still raise & restore Platinum title stripes
             * if it fell behind a plainDBox bar or lost hiliting after suspend/resume. */
            sp_shell_ensure_doc_hilite_mac();
        }
    }
    if (!s_active_doc || hit != s_active_doc->window) return;

    if (part == inGoAway) {
        if (TrackGoAway(hit, ev->where)) {
            if (s_cfg.on_command) {
                s_cfg.on_command(s_cfg.user, SP_CMD_CLOSE_DOC);
            } else if (!s_cfg.on_may_close || s_cfg.on_may_close(s_cfg.user, 1)) {
                s_done = 1;
            }
        }
    } else if (part == inDrag) {
        Rect drag_r = qd.screenBits.bounds;
        drag_r.top += 20;
        DragWindow(hit, ev->where, &drag_r);
    } else if (part == inGrow) {
        Rect limits;
        long sz;
        SetRect(&limits, 260, 180, qd.screenBits.bounds.right - 16,
                qd.screenBits.bounds.bottom - 52);
        sz = GrowWindow(hit, ev->where, &limits);
        if (sz != 0) {
            sp_docwin_resize_mac(s_active_doc, s_cfg.state, (int)(sz & 0xFFFF), (int)(sz >> 16));
        }
    } else if (part == inZoomIn || part == inZoomOut) {
        sp_docwin_handle_zoom_mac(s_active_doc, s_cfg.state, ev->where, part);
    } else if (part == inContent) {
        Point local = ev->where;
        ControlHandle ctrl = NULL;
        SetPort(hit);
        GlobalToLocal(&local);
        if (FindControl(local, hit, &ctrl) && ctrl) {
            short cpart = TrackControl(ctrl, local, NULL);
            if (cpart) {
                sp_docwin_handle_scroll_mac(s_active_doc, s_cfg.state, ctrl, cpart);
                if (s_cfg.on_scroll_changed) s_cfg.on_scroll_changed(s_cfg.user, s_active_doc);
            }
        } else {
            int ro = s_active_doc->ruler_offset;
            Point clocal = local;
            /* Ruler-drag guide creation: top ruler -> horizontal, left ruler -> vertical. */
            if (ro > 0 && s_cfg.on_guide_add &&
                s_cfg.state && s_cfg.state->doc_loaded && !s_cfg.state->in_modal) {
                int from_top = (local.v >= 0 && local.v < ro &&
                                local.h >= ro && local.h < ro + s_active_doc->canvas_w);
                int from_left = (local.h >= 0 && local.h < ro &&
                                 local.v >= ro && local.v < ro + s_active_doc->canvas_h);
                if (from_top || from_left) {
                    int prev_v = -1;
                    while (StillDown()) {
                        Point cur;
                        int pos;
                        GetMouse(&cur);
                        pos = from_top ? (int)(cur.v - ro) : (int)(cur.h - ro);
                        if (pos != prev_v) {
                            if (prev_v >= 0) {
                                if (from_top && prev_v < s_active_doc->canvas_h) {
                                    sp_docwin_xor_line_mac(s_active_doc, 0, prev_v,
                                                           s_active_doc->canvas_w, prev_v);
                                } else if (from_left && prev_v < s_active_doc->canvas_w) {
                                    sp_docwin_xor_line_mac(s_active_doc, prev_v, 0,
                                                           prev_v, s_active_doc->canvas_h);
                                }
                            }
                            if (pos >= 0) {
                                if (from_top && pos < s_active_doc->canvas_h) {
                                    sp_docwin_xor_line_mac(s_active_doc, 0, pos,
                                                           s_active_doc->canvas_w, pos);
                                } else if (from_left && pos < s_active_doc->canvas_w) {
                                    sp_docwin_xor_line_mac(s_active_doc, pos, 0,
                                                           pos, s_active_doc->canvas_h);
                                }
                            }
                            prev_v = pos;
                        }
                    }
                    if (prev_v >= 0) {
                        if (from_top && prev_v < s_active_doc->canvas_h) {
                            int dy = 0;
                            sp_docwin_xor_line_mac(s_active_doc, 0, prev_v,
                                                   s_active_doc->canvas_w, prev_v);
                            sp_docwin_view_to_doc(s_active_doc, 0, prev_v, NULL, &dy);
                            s_cfg.on_guide_add(s_cfg.user, 'h', dy);
                        } else if (from_left && prev_v < s_active_doc->canvas_w) {
                            int dx = 0;
                            sp_docwin_xor_line_mac(s_active_doc, prev_v, 0,
                                                   prev_v, s_active_doc->canvas_h);
                            sp_docwin_view_to_doc(s_active_doc, prev_v, 0, &dx, NULL);
                            s_cfg.on_guide_add(s_cfg.user, 'v', dx);
                        }
                    }
                    return;
                }
            }
            clocal.h = (short)(clocal.h - ro);
            clocal.v = (short)(clocal.v - ro);
            if (clocal.h < 0 || clocal.v < 0 ||
                clocal.h >= s_active_doc->canvas_w || clocal.v >= s_active_doc->canvas_h) {
                return;
            }
            if (s_space_down || (s_cfg.state && s_cfg.state->active_tool == SP_TOOL_HAND)) {
                /* Spacebar / Hand-tool cooperative pan inside StillDown(). */
                Point prev = ev->where;
                while (StillDown()) {
                    Point cur;
                    GetMouse(&cur);
                    LocalToGlobal(&cur);
                    if (cur.h != prev.h || cur.v != prev.v) {
                        int dx = prev.h - cur.h;
                        int dy = prev.v - cur.v;
                        int zoom = s_active_doc->zoom_pct > 0 ? s_active_doc->zoom_pct : 100;
                        s_active_doc->scroll_x += (int)(((int64_t)dx * 100) / zoom);
                        s_active_doc->scroll_y += (int)(((int64_t)dy * 100) / zoom);
                        sp_docwin_sync_scrollbars_mac(s_active_doc, s_cfg.state);
                        sp_docwin_inval_canvas_mac(s_active_doc);
                        sp_docwin_inval_rulers_mac(s_active_doc);
                        prev = cur;
                    }
                }
                if (s_cfg.on_scroll_changed) s_cfg.on_scroll_changed(s_cfg.user, s_active_doc);
            } else if (s_cfg.on_canvas_click) {
                s_cfg.on_canvas_click(s_cfg.user, clocal, (unsigned)ev->modifiers);
            }
        }
    }
}

static int poll_space_key_down(void)
{
    uint8_t km[16];
    memset(km, 0, sizeof(km));
    GetKeys(km);
    /* Classic Mac virtual keycode 49 (Spacebar): byte 6, bit 1. */
    return ((km[6] & 0x02u) != 0);
}

static void poll_canvas_cursor(void)
{
    Point pt;
    int ro, vx, vy, dx, dy;
    GrafPtr saved;
    if (!s_active_doc || !s_active_doc->window || !s_cfg.state) return;
    if (!s_cfg.state->doc_loaded || s_cfg.state->in_modal || s_suspended) return;

    GetPort(&saved);
    SetPort(s_active_doc->window);
    GetMouse(&pt);
    SetPort(saved);

    ro = s_active_doc->ruler_offset;
    vx = (int)pt.h - ro;
    vy = (int)pt.v - ro;
    if (vx < 0 || vy < 0 || vx >= s_active_doc->canvas_w || vy >= s_active_doc->canvas_h) {
        return;
    }
    sp_docwin_view_to_doc(s_active_doc, vx, vy, &dx, &dy);
    if (dx == s_last_cursor_dx && dy == s_last_cursor_dy) return;
    s_last_cursor_dx = dx;
    s_last_cursor_dy = dy;
    s_cfg.state->cursor_doc_x = dx;
    s_cfg.state->cursor_doc_y = dy;
    s_cfg.state->has_cursor = 1;
    if (s_cfg.state->info_palette_open) {
        sp_info_ui_refresh_mac(s_cfg.state);
    }
    if (s_active_doc->ruler_offset > 0) {
        sp_docwin_inval_rulers_mac(s_active_doc);
    }
    if (s_cfg.on_cursor_moved) {
        s_cfg.on_cursor_moved(s_cfg.user, dx, dy);
    }
}

void sp_shell_handle_update_mac(WindowPtr w)
{
    GrafPtr saved;
    if (!w) return;
    GetPort(&saved);
    SetPort(w);
    BeginUpdate(w);
    {
        int dslot = find_doc_slot_by_win(w);
        if (dslot >= 0) {
            SpAppState *dst = s_cfg.on_doc_state ? s_cfg.on_doc_state(s_cfg.user, (uint32_t)dslot) : s_cfg.state;
            const char *ph = (dslot == s_active_idx && s_cfg.phase_label)
                ? s_cfg.phase_label(s_cfg.user)
                : (dst && dst->dirty ? "Modified" : "Ready");
            if (dst) sp_docwin_paint_mac(&s_docs[dslot], dst, ph);
        } else if (w == sp_tools_ui_tools_win()) {
            sp_tools_ui_paint_tools_mac(s_cfg.state);
        } else if (w == sp_tools_ui_options_win()) {
            sp_tools_ui_paint_options_mac(s_cfg.state);
        } else if (w == sp_layers_ui_layers_win()) {
            sp_layers_ui_paint_layers_mac(s_cfg.state);
        } else if (w == sp_layers_ui_history_win()) {
            sp_layers_ui_paint_history_mac(s_cfg.state);
        } else if (w == sp_props_ui_win()) {
            sp_props_ui_paint_mac(s_cfg.state);
        } else if (w == sp_color_ui_win()) {
            sp_color_ui_paint_mac(s_cfg.state);
        } else if (w == sp_info_ui_win()) {
            sp_info_ui_paint_mac(s_cfg.state);
        } else if (w == s_doctab_win) {
            sync_doctab_strip();
            shui_doctabs_draw_mac(&s_doctab_strip);
        } else if (w == s_taskbar_win) {
            draw_taskbar_mac();
        }
    }
    EndUpdate(w);
    if (s_active_doc && s_active_doc->window) SetPort(s_active_doc->window);
    else SetPort(saved);
}

void sp_shell_run_mac(void)
{
    EventRecord ev;
    while (!s_done) {
        unsigned delay = s_cfg.on_idle ? s_cfg.on_idle(s_cfg.user) : 10u;
        int prev_space = s_space_down;
        s_space_down = poll_space_key_down();
        if (s_space_down != prev_space && s_cfg.on_space_spring &&
            (!s_space_down || !s_cfg.state ||
             (!s_cfg.state->rename_active && !s_cfg.state->in_modal))) {
            s_cfg.on_space_spring(s_cfg.user, s_space_down);
        }
        poll_canvas_cursor();
        if (!WaitNextEvent(everyEvent, &ev, delay, NULL)) {
            continue;
        }
        switch (ev.what) {
        case updateEvt:
            sp_shell_handle_update_mac((WindowPtr)ev.message);
            break;
        case activateEvt: {
            int dslot = find_doc_slot_by_win((WindowPtr)ev.message);
            if (dslot >= 0) {
                int is_act = ((ev.modifiers & activeFlag) != 0);
                sp_docwin_set_active_chrome_mac(&s_docs[dslot], is_act);
                if (is_act && dslot == s_active_idx && s_active_doc) {
                    sp_docwin_inval_status_mac(s_active_doc);
                }
            }
            break;
        }
        case osEvt:
            /* Events.h: suspendResumeMessage = 0x01, resumeFlag = 0x01. */
            if (((ev.message >> 24) & 0xFF) == 0x01) {
                handle_suspend_resume((ev.message & 0x01) != 0);
            }
            break;
        case kHighLevelEvent:
            AEProcessAppleEvent(&ev);
            break;
        case mouseDown:
            handle_mousedown(&ev);
            break;
        case keyDown:
        case autoKey: {
            int ch = ev.message & 0xFF;
            if (s_cfg.state && s_cfg.state->rename_active &&
                (ev.modifiers & cmdKey) == 0 &&
                sp_layers_ui_handle_rename_key_mac(s_cfg.state, ch, &s_cfg.layers_cb)) {
                break;
            }
            if (ch == ' ' && (ev.modifiers & cmdKey) == 0) {
                if (ev.what == keyDown && !s_space_down) {
                    s_space_down = 1;
                    if (s_cfg.on_space_spring && (!s_cfg.state || !s_cfg.state->in_modal)) {
                        s_cfg.on_space_spring(s_cfg.user, 1);
                    }
                }
            } else if ((ev.modifiers & cmdKey) != 0 && ev.what == keyDown) {
                long choice;
                int cmd;
                sp_shell_sync_menus_mac();
                choice = MenuKey((char)ch);
                HiliteMenu(0);
                cmd = sp_menus_resolve_choice_mac(s_cfg.menu_model, choice);
                if (cmd != 0) dispatch_shell_cmd(cmd);
                else if (ch == 'w' || ch == 'W') {
                    if (s_cfg.on_command) s_cfg.on_command(s_cfg.user, SP_CMD_CLOSE_DOC);
                    else if (!s_cfg.on_may_close || s_cfg.on_may_close(s_cfg.user, 1)) s_done = 1;
                }
            } else if (s_cfg.on_key) {
                s_cfg.on_key(s_cfg.user, ch, (unsigned)ev.modifiers);
            }
            break;
        }
        case keyUp:
            if ((ev.message & 0xFF) == ' ' && s_space_down) {
                s_space_down = 0;
                if (s_cfg.on_space_spring) s_cfg.on_space_spring(s_cfg.user, 0);
            }
            break;
        default:
            break;
        }
    }

    if (s_ae_odoc_handler) {
        AERemoveEventHandler(kCoreEventClass, kAEOpenDocuments, s_ae_odoc_handler, false);
        DisposeAEEventHandlerUPP(s_ae_odoc_handler);
        s_ae_odoc_handler = NULL;
    }
    if (s_ae_handler) {
        AERemoveEventHandler(kCoreEventClass, kAEOpenApplication, s_ae_handler, false);
        AERemoveEventHandler(kCoreEventClass, kAEQuitApplication, s_ae_handler, false);
        DisposeAEEventHandlerUPP(s_ae_handler);
        s_ae_handler = NULL;
    }
    if (s_cfg.on_dispose) s_cfg.on_dispose(s_cfg.user);
    if (s_doctab_win) { DisposeWindow(s_doctab_win); s_doctab_win = NULL; s_doctab_shown = 0; }
    if (s_taskbar_win) { DisposeWindow(s_taskbar_win); s_taskbar_win = NULL; s_taskbar_shown = 0; }
    sp_info_ui_dispose_mac();
    sp_color_ui_dispose_mac();
    sp_layers_ui_dispose_mac();
    sp_tools_ui_dispose_mac();
    {
        uint32_t i;
        for (i = 0; i < SP_DOCWIN_MAX_DOCS; ++i) {
            if (s_docs[i].active) sp_docwin_dispose_mac(&s_docs[i]);
        }
        s_active_doc = NULL;
        s_active_idx = -1;
    }
    sp_menus_dispose_mac();
    if (s_registered) UnregisterAppearanceClient();
}

#endif /* !SP_HOST_TEST */
