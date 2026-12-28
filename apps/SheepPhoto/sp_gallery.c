#include "sp_gallery.h"

#include <stdio.h>
#include <string.h>

/* Exact Filter Gallery categories from schema.json menu[2]. */
static const char *const kGalCats[SP_GALLERY_CAT_COUNT] = {
    "Artistic",
    "Brush Strokes",
    "Distort",
    "Sketch",
    "Stylize",
    "Texture"
};

int sp_gallery_category_count(void)
{
    return SP_GALLERY_CAT_COUNT;
}

const char *sp_gallery_category_name(int cat_idx)
{
    if (cat_idx < 0 || cat_idx >= SP_GALLERY_CAT_COUNT) return "";
    return kGalCats[cat_idx];
}

int sp_gallery_category_index_for_group(const char *menu_group)
{
    int i;
    if (!menu_group) return -1;
    for (i = 0; i < SP_GALLERY_CAT_COUNT; ++i) {
        if (strcmp(menu_group, kGalCats[i]) == 0) return i;
    }
    return -1;
}

int sp_gallery_total_filters(const SpSchemaCatalog *cat)
{
    uint32_t i;
    int count = 0;
    if (!cat) return 0;
    for (i = 0; i < cat->cmd_count; ++i) {
        if (cat->cmds[i].category == SP_CAT_GALLERY) count++;
    }
    return count;
}

int sp_gallery_category_filter_count(const SpSchemaCatalog *cat, int cat_idx)
{
    uint32_t i;
    int count = 0;
    const char *want;
    if (!cat || cat_idx < 0 || cat_idx >= SP_GALLERY_CAT_COUNT) return 0;
    want = kGalCats[cat_idx];
    for (i = 0; i < cat->cmd_count; ++i) {
        if (cat->cmds[i].category == SP_CAT_GALLERY &&
            strcmp(cat->cmds[i].menu_group, want) == 0) {
            count++;
        }
    }
    return count;
}

static void populate_category_list(SpGalleryModel *m, int cat_idx)
{
    uint32_t i;
    const char *want;
    m->list_count = 0;
    if (!m->catalog || cat_idx < 0 || cat_idx >= SP_GALLERY_CAT_COUNT) return;
    want = kGalCats[cat_idx];
    for (i = 0; i < m->catalog->cmd_count && m->list_count < SP_GALLERY_MAX_PER_CAT; ++i) {
        if (m->catalog->cmds[i].category == SP_CAT_GALLERY &&
            strcmp(m->catalog->cmds[i].menu_group, want) == 0) {
            m->cmd_indices[m->list_count++] = (int)i;
        }
    }
}

static void load_selected_filter_model(SpGalleryModel *m)
{
    int cmd_idx;
    if (!m || !m->catalog || m->list_count <= 0 ||
        m->selected_list_idx < 0 || m->selected_list_idx >= m->list_count) {
        m->has_filter = 0;
        return;
    }
    cmd_idx = m->cmd_indices[m->selected_list_idx];
    if (cmd_idx < 0 || (uint32_t)cmd_idx >= m->catalog->cmd_count) {
        m->has_filter = 0;
        return;
    }
    m->has_filter = sp_dialog_model_init(&m->dlg, m->catalog,
                                         &m->catalog->cmds[cmd_idx], 640, 480);
    if (m->has_filter) {
        m->dlg.supports_preview = 1;
        m->dlg.preview_enabled = m->preview_enabled;
    }
}

int sp_gallery_select_category(SpGalleryModel *m, int cat_idx)
{
    if (!m || !m->catalog || cat_idx < 0 || cat_idx >= SP_GALLERY_CAT_COUNT) return 0;
    m->active_category = cat_idx;
    m->selected_list_idx = 0;
    m->scroll_top = 0;
    populate_category_list(m, cat_idx);
    load_selected_filter_model(m);
    return m->has_filter;
}

int sp_gallery_select_filter(SpGalleryModel *m, int list_idx)
{
    if (!m || list_idx < 0 || list_idx >= m->list_count) return 0;
    m->selected_list_idx = list_idx;
    load_selected_filter_model(m);
    return m->has_filter;
}

int sp_gallery_init(SpGalleryModel *m, const SpSchemaCatalog *cat,
                    const char *initial_cmd_id)
{
    int start_cat = 0;
    int start_row = 0;
    int c;

    if (!m || !cat) return 0;
    memset(m, 0, sizeof(*m));
    m->catalog = cat;
    m->preview_enabled = 1;

    if (initial_cmd_id && initial_cmd_id[0]) {
        int idx = sp_schema_find_cmd(cat, initial_cmd_id);
        if (idx >= 0 && cat->cmds[idx].category == SP_CAT_GALLERY) {
            int g = sp_gallery_category_index_for_group(cat->cmds[idx].menu_group);
            if (g >= 0) {
                start_cat = g;
                populate_category_list(m, start_cat);
                for (c = 0; c < m->list_count; ++c) {
                    if (m->cmd_indices[c] == idx) {
                        start_row = c;
                        break;
                    }
                }
            }
        }
    }

    if (m->list_count == 0) {
        /* Pick requested category, or first non-empty category if catalog is partial. */
        if (!sp_gallery_select_category(m, start_cat)) {
            for (c = 0; c < SP_GALLERY_CAT_COUNT; ++c) {
                if (sp_gallery_select_category(m, c)) return 1;
            }
            return 0;
        }
    } else {
        m->active_category = start_cat;
        m->selected_list_idx = start_row;
        load_selected_filter_model(m);
    }
    return m->has_filter;
}

int sp_gallery_list_count(const SpGalleryModel *m)
{
    return m ? m->list_count : 0;
}

int sp_gallery_cmd_index(const SpGalleryModel *m, int list_idx)
{
    if (!m || list_idx < 0 || list_idx >= m->list_count) return -1;
    return m->cmd_indices[list_idx];
}

void sp_gallery_reset_current(SpGalleryModel *m)
{
    if (!m || !m->has_filter) return;
    sp_dialog_model_reset_defaults(&m->dlg);
}

int sp_gallery_hit_list_row(int lx, int ly, int list_left, int list_right,
                            int list_top, int list_bottom, int row_h,
                            int scroll_top, int list_count)
{
    int row;
    if (lx < list_left || lx > list_right || ly < list_top || ly >= list_bottom) return -1;
    if (row_h <= 0 || list_count <= 0) return -1;
    row = scroll_top + (ly - list_top) / row_h;
    if (row < 0 || row >= list_count) return -1;
    return row;
}

int sp_gallery_encode_params_json(const SpGalleryModel *m, char *out, size_t cap)
{
    if (!m || !m->has_filter) return -1;
    return sp_dialog_encode_params_json(&m->dlg, out, cap);
}

int sp_gallery_encode_exec_json(const SpGalleryModel *m, char *out, size_t cap)
{
    if (!m || !m->has_filter) return -1;
    return sp_dialog_encode_exec_json(&m->dlg, out, cap, NULL);
}

int sp_gallery_encode_preview_json(const SpGalleryModel *m, char *out, size_t cap)
{
    if (!m || !m->has_filter) return -1;
    return sp_dialog_encode_preview_json(&m->dlg, out, cap);
}

/* --- Classic Mac OS 9 split Filter Gallery browser modal dialog (520 x 372) --- */

#if !defined(SP_HOST_TEST)
#include "LabKit.h"
#include "LabSave.h"
#include "Platinum.h"
#include "Selection.h"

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
    kGalModalClass   = 4u,
    kGalPopupTag     = 'mhan',
    kGalDefaultTag   = 'dflt',
    kGalCatMenuId    = 982,
    kGalParamMenuBase = 983, /* 983..989: max 7 param popups */
    kGalMaxParamMenus = 7,
    kGalPerPage      = 7,    /* all 47 gallery filters have <= 7 params */
    kGalListX        = 12,
    kGalListY        = 66,
    kGalListW        = 166,
    kGalListH        = 250,
    kGalRowH         = 20,
    kGalVisRows      = 12,
    kGalRightX       = 216,
    kGalRightW       = 292,
    kGalParamTop     = 66,
    kGalParamRowH    = 34,
    kGalSliderMax    = 1000
};

typedef struct {
    WindowPtr win;
    SpGalleryModel *model;
    const SpGalleryCallbacks *cb;
    MenuHandle    cat_menu;
    ControlHandle cat_popup;
    ControlHandle list_vscroll;
    ControlHandle chk_preview;
    ControlHandle btn_prev;
    ControlHandle btn_next;
    ControlHandle btn_reset;
    ControlHandle btn_cancel;
    ControlHandle btn_ok;
    ControlHandle param_ctrls[kGalPerPage];
    MenuHandle    param_menus[kGalMaxParamMenus];
    int           param_page;
    int           param_page_count;
    int           dirty_preview;
    ULONGINT      dirty_ticks;
    int           preview_sent;
} SpGalleryUi;

static SpGalleryUi *s_live_gal = NULL;

static int gal_param_to_slider(const SpSchemaParam *p, float v)
{
    float span = p->max_val - p->min_val;
    int s;
    if (span <= 0.0f) return 0;
    s = (int)(((v - p->min_val) / span) * (float)kGalSliderMax + 0.5f);
    if (s < 0) s = 0;
    if (s > kGalSliderMax) s = kGalSliderMax;
    return s;
}

static float gal_slider_to_param(const SpSchemaParam *p, int s)
{
    float t = (float)s / (float)kGalSliderMax;
    float v = p->min_val + t * (p->max_val - p->min_val);
    if (p->type == SP_PT_INT) {
        v = (float)(int)(v + ((v >= 0.0f) ? 0.5f : -0.5f));
    }
    if (v < p->min_val) v = p->min_val;
    if (v > p->max_val) v = p->max_val;
    return v;
}

static void gal_dispose_param_controls(SpGalleryUi *ui)
{
    int i;
    for (i = 0; i < kGalPerPage; ++i) {
        if (ui->param_ctrls[i]) {
            DisposeControl(ui->param_ctrls[i]);
            ui->param_ctrls[i] = NULL;
        }
    }
    for (i = 0; i < kGalMaxParamMenus; ++i) {
        if (ui->param_menus[i]) {
            DeleteMenu((short)(kGalParamMenuBase + i));
            DisposeMenu(ui->param_menus[i]);
            ui->param_menus[i] = NULL;
        }
    }
}

static void gal_update_scrollbar(SpGalleryUi *ui)
{
    int max_top;
    RGBColor saved_bg;
    if (!ui->list_vscroll) return;
    max_top = ui->model->list_count - kGalVisRows;
    if (max_top < 0) max_top = 0;
    if (ui->model->scroll_top > max_top) ui->model->scroll_top = max_top;
    if (ui->model->scroll_top < 0) ui->model->scroll_top = 0;
    theme_bg_push(&saved_bg);
    SetControlMaximum(ui->list_vscroll, (short)max_top);
    SetControlValue(ui->list_vscroll, (short)ui->model->scroll_top);
    theme_bg_pop(&saved_bg);
}

static void gal_build_param_controls(SpGalleryUi *ui)
{
    SpDialogModel *d = &ui->model->dlg;
    int start, end, slot;
    Rect r;
    Str255 title;
    RGBColor saved_bg;

    gal_dispose_param_controls(ui);
    if (!ui->model->has_filter || !d->cmd) {
        ui->param_page = 0;
        ui->param_page_count = 1;
        return;
    }

    ui->param_page_count = (d->param_count == 0)
        ? 1
        : (int)((d->param_count + (uint32_t)kGalPerPage - 1u) / (uint32_t)kGalPerPage);
    if (ui->param_page < 0) ui->param_page = 0;
    if (ui->param_page >= ui->param_page_count) ui->param_page = ui->param_page_count - 1;

    SetPort(ui->win);
    theme_bg_push(&saved_bg);

    if (ui->btn_prev) {
        if (ui->param_page_count > 1) {
            ShowControl(ui->btn_prev);
            HiliteControl(ui->btn_prev, (short)(ui->param_page == 0 ? 255 : 0));
        } else {
            HideControl(ui->btn_prev);
        }
    }
    if (ui->btn_next) {
        if (ui->param_page_count > 1) {
            ShowControl(ui->btn_next);
            HiliteControl(ui->btn_next, (short)(ui->param_page + 1 >= ui->param_page_count ? 255 : 0));
        } else {
            HideControl(ui->btn_next);
        }
    }

    start = ui->param_page * kGalPerPage;
    end = start + kGalPerPage;
    if (end > (int)d->param_count) end = (int)d->param_count;

    for (slot = 0; start + slot < end; ++slot) {
        int pidx = start + slot;
        const SpSchemaParam *p = &d->catalog->params[d->cmd->param_start + d->param_indices[pidx]];
        const SpDialogValue *v = &d->values[pidx];
        int ry = kGalParamTop + slot * kGalParamRowH;
        long ref = (long)(100 + slot);

        if (p->type == SP_PT_RANGE || p->type == SP_PT_INT || p->type == SP_PT_NUMBER) {
            SetRect(&r, kGalRightX + 94, (short)(ry + 8), kGalRightX + kGalRightW - 52, (short)(ry + 26));
            ui->param_ctrls[slot] = NewControl(ui->win, &r, (ConstStr255Param)"\000", true,
                                               (short)gal_param_to_slider(p, v->num_val),
                                               0, kGalSliderMax, SP_CTRL_SLIDER, ref);
        } else if (p->type == SP_PT_BOOL) {
            char mkey[32];
            sp_utf8_to_macroman(p->key, mkey, sizeof(mkey));
            LabPString(title, mkey);
            SetRect(&r, kGalRightX + 94, (short)(ry + 7), kGalRightX + kGalRightW - 8, (short)(ry + 27));
            ui->param_ctrls[slot] = NewControl(ui->win, &r, title, true,
                                               (short)(v->bool_val ? 1 : 0),
                                               0, 1, SP_CTRL_CHECK_BOX, ref);
        } else if (p->type == SP_PT_CHOICE) {
            short mid = (short)(kGalParamMenuBase + slot);
            MenuHandle mh = NewMenu(mid, (ConstStr255Param)"\000");
            if (mh) {
                uint32_t max_c = (p->choice_count > 31u) ? 31u : p->choice_count;
                uint32_t ci;
                for (ci = 0; ci < max_c; ++ci) {
                    const char *cs = sp_schema_choice_str(d->catalog, p, ci);
                    char mcs[64];
                    sp_utf8_to_macroman(cs ? cs : "", mcs, sizeof(mcs));
                    LabPString(title, mcs);
                    AppendMenu(mh, (ConstStr255Param)"\001 ");
                    SetMenuItemText(mh, (short)(ci + 1u), title);
                }
                ui->param_menus[slot] = mh;
                InsertMenu(mh, -1);
                SetRect(&r, kGalRightX + 94, (short)(ry + 6), kGalRightX + kGalRightW - 6, (short)(ry + 26));
                ui->param_ctrls[slot] = NewControl(ui->win, &r, (ConstStr255Param)"\000", true,
                                                   0, mid, 0, SP_CTRL_POPUP_BUTTON, ref);
                if (ui->param_ctrls[slot]) {
                    (void)SetControlData(ui->param_ctrls[slot], 0, kGalPopupTag, sizeof(MenuHandle), &mh);
                    SetControlMaximum(ui->param_ctrls[slot], (short)(max_c ? max_c : 1));
                    SetControlValue(ui->param_ctrls[slot],
                                    (short)((v->choice_idx < (int)max_c ? v->choice_idx : 0) + 1));
                }
            }
        }
    }
    theme_bg_pop(&saved_bg);
}

static void gal_paint_list(SpGalleryUi *ui)
{
    unsigned long fg = LabText();
    unsigned long sel_bg = labSelection(0);
    unsigned long sel_fg = labSelection(1);
    Rect list_r, clip_r;
    RgnHandle saved_clip;
    int i, y;

    SetRect(&list_r, kGalListX, kGalListY, kGalListX + kGalListW, kGalListY + kGalListH);
    ForeColor(blackColor);
    BackColor(whiteColor);
    boxFill(list_r.left, list_r.top, list_r.right - list_r.left, list_r.bottom - list_r.top, paper);
    (void)DrawThemeListBoxFrame(&list_r, 1);

    saved_clip = NewRgn();
    GetClip(saved_clip);
    SetRect(&clip_r, list_r.left + 1, list_r.top + 1, list_r.right - 1, list_r.bottom - 1);
    ClipRect(&clip_r);

    y = kGalListY + 1;
    for (i = ui->model->scroll_top;
         i < ui->model->list_count && i < ui->model->scroll_top + kGalVisRows; ++i) {
        int cidx = ui->model->cmd_indices[i];
        int is_sel = (i == ui->model->selected_list_idx);
        char mlbl[64];
        if (is_sel) {
            boxFill(kGalListX + 1, y, kGalListW - 2, kGalRowH, sel_bg);
            font(9, bold, sel_fg);
        } else {
            font(9, normal, fg);
        }
        if (cidx >= 0 && (uint32_t)cidx < ui->model->catalog->cmd_count) {
            sp_utf8_to_macroman(ui->model->catalog->cmds[cidx].label, mlbl, sizeof(mlbl));
            clipped(kGalListX + 6, y + 14, kGalListW - 12, mlbl);
        }
        y += kGalRowH;
    }

    SetClip(saved_clip);
    DisposeRgn(saved_clip);
    ForeColor(blackColor);
    BackColor(whiteColor);
}

static void gal_paint_param_value(SpGalleryUi *ui, int slot)
{
    SpDialogModel *d = &ui->model->dlg;
    int pidx = ui->param_page * kGalPerPage + slot;
    unsigned long bg = LabSurface();
    unsigned long fg = LabText();
    const SpSchemaParam *p;
    char valstr[48];
    int ry;

    if (!ui->model->has_filter || !d->cmd || pidx < 0 || pidx >= (int)d->param_count) return;
    p = &d->catalog->params[d->cmd->param_start + d->param_indices[pidx]];
    ry = kGalParamTop + slot * kGalParamRowH;
    if (p->type == SP_PT_RANGE || p->type == SP_PT_INT || p->type == SP_PT_NUMBER) {
        boxFill(kGalRightX + kGalRightW - 48, ry + 6, 48, 22, bg);
        sp_dialog_format_value(p, &d->values[pidx], valstr, sizeof(valstr));
        font(9, normal, fg);
        clipped(kGalRightX + kGalRightW - 46, ry + 20, 44, valstr);
    }
    ForeColor(blackColor);
    BackColor(whiteColor);
}

static void gal_paint_right_pane(SpGalleryUi *ui)
{
    unsigned long bg = LabSurface();
    unsigned long fg = LabText();
    SpDialogModel *d = &ui->model->dlg;
    int start, end, slot;
    char mhdr[64];

    boxFill(kGalRightX - 2, 34, kGalRightW + 4, 286, bg);
    if (!ui->model->has_filter || !d->cmd) {
        font(9, normal, shade);
        label(kGalRightX + 10, 80, "No filter selected.");
        return;
    }

    sp_utf8_to_macroman(d->cmd->label, mhdr, sizeof(mhdr));
    font(11, bold, fg);
    clipped(kGalRightX, 51, kGalRightW - 60, mhdr);
    if (ui->param_page_count > 1) {
        char pbuf[24];
        snprintf(pbuf, sizeof(pbuf), "%d/%d", ui->param_page + 1, ui->param_page_count);
        font(9, normal, shade);
        label(kGalRightX + kGalRightW - 36, 51, pbuf);
    }
    boxFill(kGalRightX, 57, kGalRightW, 1, shade);

    start = ui->param_page * kGalPerPage;
    end = start + kGalPerPage;
    if (end > (int)d->param_count) end = (int)d->param_count;
    for (slot = 0; start + slot < end; ++slot) {
        int pidx = start + slot;
        const SpSchemaParam *p = &d->catalog->params[d->cmd->param_start + d->param_indices[pidx]];
        int ry = kGalParamTop + slot * kGalParamRowH;
        char mkey[32];
        sp_utf8_to_macroman(p->key, mkey, sizeof(mkey));
        font(9, normal, fg);
        clipped(kGalRightX, ry + 20, 88, mkey);
        gal_paint_param_value(ui, slot);
    }
    ForeColor(blackColor);
    BackColor(whiteColor);
}

static void gal_paint(SpGalleryUi *ui)
{
    unsigned long bg = LabSurface();
    unsigned long fg = LabText();
    RGBColor saved_bg;

    boxFill(0, 0, SP_GALLERY_DLG_W, SP_GALLERY_DLG_H, bg);
    font(11, bold, fg);
    label(14, 21, "Filter Gallery");
    boxFill(10, 29, SP_GALLERY_DLG_W - 20, 1, shade);
    boxFill(206, 36, 1, 282, shade);
    gal_paint_list(ui);
    gal_paint_right_pane(ui);
    boxFill(10, 328, SP_GALLERY_DLG_W - 20, 1, shade);

    theme_bg_push(&saved_bg);
    DrawControls(ui->win);
    theme_bg_pop(&saved_bg);
}

static pascal void gal_slider_action(ControlHandle ctrl, short part)
{
    SpGalleryUi *ui = s_live_gal;
    SpDialogModel *d;
    int slot, pidx;
    const SpSchemaParam *p;
    (void)part;
    if (!ui || !ctrl || !ui->model->has_filter) return;
    d = &ui->model->dlg;
    slot = (int)GetControlReference(ctrl) - 100;
    if (slot < 0 || slot >= kGalPerPage) return;
    pidx = ui->param_page * kGalPerPage + slot;
    if (pidx < 0 || pidx >= (int)d->param_count || !d->cmd) return;
    p = &d->catalog->params[d->cmd->param_start + d->param_indices[pidx]];
    d->values[pidx].num_val = gal_slider_to_param(p, (int)GetControlValue(ctrl));
    SetPort(ui->win);
    gal_paint_param_value(ui, slot);
    theme_bg_apply();
    ui->dirty_preview = 1;
    ui->dirty_ticks = TickCount();
}

static pascal void gal_scroll_action(ControlHandle ctrl, short part)
{
    SpGalleryUi *ui = s_live_gal;
    int cur, max_v, next;
    if (!ui || !ctrl) return;
    cur = ui->model->scroll_top;
    max_v = (int)GetControlMaximum(ctrl);
    next = cur;
    if (part == inUpButton) next = cur - 1;
    else if (part == inDownButton) next = cur + 1;
    else if (part == inPageUp) next = cur - kGalVisRows;
    else if (part == inPageDown) next = cur + kGalVisRows;
    if (next < 0) next = 0;
    if (next > max_v) next = max_v;
    if (next != cur) {
        ui->model->scroll_top = next;
        SetPort(ui->win);
        theme_bg_apply();
        SetControlValue(ctrl, (short)next);
        gal_paint_list(ui);
        theme_bg_apply();
    }
}

static void gal_flush_preview(SpGalleryUi *ui)
{
    char pjson[1664];
    int len;
    if (!ui->cb) return;
    if (!ui->model->preview_enabled || !ui->model->has_filter) {
        if (ui->preview_sent && ui->cb->on_preview_clear) {
            ui->cb->on_preview_clear(ui->cb->user);
            ui->preview_sent = 0;
        }
        ui->dirty_preview = 0;
        return;
    }
    if (!ui->cb->on_preview_set) { ui->dirty_preview = 0; return; }
    len = sp_gallery_encode_preview_json(ui->model, pjson, sizeof(pjson));
    if (len > 0) {
        ui->cb->on_preview_set(ui->cb->user, pjson, (uint32_t)len);
        ui->preview_sent = 1;
    }
    ui->dirty_preview = 0;
}

int sp_gallery_run_modal(SpGalleryModel *m, SpAppState *st,
                         const SpGalleryCallbacks *cb)
{
    SpGalleryUi ui;
    Rect screen, r, win_b;
    Str255 t;
    Boolean is_def = true;
    GrafPtr saved_port;
    ControlActionUPP sl_upp, sc_upp;
    EventRecord ev;
    int i, done = 0, accepted = 0;

    if (!m || !st || !m->catalog) return 0;
    memset(&ui, 0, sizeof(ui));
    ui.model = m;
    ui.cb = cb;

    screen = qd.screenBits.bounds;
    SetRect(&r,
            (short)((screen.right - SP_GALLERY_DLG_W) / 2),
            (short)((screen.bottom - SP_GALLERY_DLG_H + 24) / 2),
            (short)((screen.right + SP_GALLERY_DLG_W) / 2),
            (short)((screen.bottom + SP_GALLERY_DLG_H + 24) / 2));
    if (r.top < 42) OffsetRect(&r, 0, (short)(42 - r.top));

    GetPort(&saved_port);
    sp_state_modal_enter(st);
    if (CreateNewWindow(kGalModalClass, 0u, &r, &ui.win) != 0 || !ui.win) {
        sp_state_modal_exit(st);
        SetPort(saved_port);
        return 0;
    }
    LabPString(t, "Filter Gallery");
    SetWTitle(ui.win, t);
    (void)SetThemeWindowBackground(ui.win, 1, true);
    SetPort(ui.win);
    SetRect(&win_b, 0, 0, SP_GALLERY_DLG_W, SP_GALLERY_DLG_H);

    ui.cat_menu = NewMenu(kGalCatMenuId, (ConstStr255Param)"\000");
    if (ui.cat_menu) {
        for (i = 0; i < SP_GALLERY_CAT_COUNT; ++i) {
            LabPString(t, kGalCats[i]);
            AppendMenu(ui.cat_menu, t);
        }
        InsertMenu(ui.cat_menu, -1);
    }
    SetRect(&r, 12, 38, 194, 58);
    ui.cat_popup = NewControl(ui.win, &r, (ConstStr255Param)"\000", true,
                              0, kGalCatMenuId, 0, SP_CTRL_POPUP_BUTTON, 1);
    if (ui.cat_popup && ui.cat_menu) {
        (void)SetControlData(ui.cat_popup, 0, kGalPopupTag, sizeof(MenuHandle), &ui.cat_menu);
        SetControlMaximum(ui.cat_popup, SP_GALLERY_CAT_COUNT);
        SetControlValue(ui.cat_popup, (short)(m->active_category + 1));
    }

    SetRect(&r, kGalListX + kGalListW, kGalListY,
            kGalListX + kGalListW + 15, kGalListY + kGalListH);
    ui.list_vscroll = NewControl(ui.win, &r, (ConstStr255Param)"\000", true,
                                 0, 0, 0, scrollBarProc, 2);
    gal_update_scrollbar(&ui);

    LabPString(t, "Preview");
    SetRect(&r, 12, 340, 86, 360);
    ui.chk_preview = NewControl(ui.win, &r, t, true,
                                (short)(m->preview_enabled ? 1 : 0), 0, 1, SP_CTRL_CHECK_BOX, 10);
    LabPString(t, "<");
    SetRect(&r, 198, 338, 224, 360);
    ui.btn_prev = NewControl(ui.win, &r, t, false, 0, 0, 1, SP_CTRL_PUSH_BUTTON, 11);
    LabPString(t, ">");
    SetRect(&r, 228, 338, 254, 360);
    ui.btn_next = NewControl(ui.win, &r, t, false, 0, 0, 1, SP_CTRL_PUSH_BUTTON, 12);
    LabPString(t, "Reset");
    SetRect(&r, 264, 338, 322, 360);
    ui.btn_reset = NewControl(ui.win, &r, t, true, 0, 0, 1, SP_CTRL_PUSH_BUTTON, 13);
    LabPString(t, "Cancel");
    SetRect(&r, 336, 338, 408, 360);
    ui.btn_cancel = NewControl(ui.win, &r, t, true, 0, 0, 1, SP_CTRL_PUSH_BUTTON, 14);
    LabPString(t, "OK");
    SetRect(&r, 422, 338, 504, 360);
    ui.btn_ok = NewControl(ui.win, &r, t, true, 0, 0, 1, SP_CTRL_PUSH_BUTTON, 15);
    if (ui.btn_ok) {
        (void)SetControlData(ui.btn_ok, 0, kGalDefaultTag, sizeof(Boolean), &is_def);
    }

    gal_build_param_controls(&ui);
    ShowWindow(ui.win);
    SelectWindow(ui.win);
    s_live_gal = &ui;
    sl_upp = NewControlActionUPP(gal_slider_action);
    sc_upp = NewControlActionUPP(gal_scroll_action);
    if (m->preview_enabled && m->has_filter) {
        ui.dirty_preview = 1;
        ui.dirty_ticks = TickCount();
    }

    while (!done) {
        unsigned delay = 4u;
        if (ui.dirty_preview && (uint32_t)(TickCount() - ui.dirty_ticks) >= 6u) {
            gal_flush_preview(&ui);
        }
        if (cb && cb->on_cooperative_idle) {
            delay = cb->on_cooperative_idle(cb->user);
            if (delay == 0 || delay > 15u) delay = 2u;
        }
        if (!WaitNextEvent(everyEvent, &ev, delay, NULL)) continue;
        if (ev.what == updateEvt) {
            WindowPtr uw = (WindowPtr)ev.message;
            if (uw == ui.win) {
                SetPort(ui.win);
                BeginUpdate(ui.win);
                gal_paint(&ui);
                EndUpdate(ui.win);
            } else if (uw && cb && cb->on_update) {
                cb->on_update(cb->user, uw);
            }
        } else if (ev.what == keyDown || ev.what == autoKey) {
            int ch = ev.message & 0xFF;
            if (ch == 13 || ch == 3) { accepted = 1; done = 1; }
            else if (ch == 27 || ((ev.modifiers & cmdKey) && ch == '.')) { accepted = 0; done = 1; }
        } else if (ev.what == mouseDown) {
            WindowPtr hit = NULL;
            short part = FindWindow(ev.where, &hit);
            if (hit != ui.win) continue;
            if (part == inDrag) {
                Rect dr = screen;
                dr.top += 20;
                DragWindow(ui.win, ev.where, &dr);
            } else if (part == inGoAway) {
                if (TrackGoAway(ui.win, ev.where)) { accepted = 0; done = 1; }
            } else if (part == inContent) {
                Point local = ev.where;
                ControlHandle ctrl = NULL;
                short fpart;
                SetPort(ui.win);
                GlobalToLocal(&local);
                fpart = FindControl(local, ui.win, &ctrl);
                if (fpart && ctrl) {
                    long ref = GetControlReference(ctrl);
                    RGBColor saved_bg;
                    if (ref == 2) {
                        theme_bg_push(&saved_bg);
                        if (fpart == inThumb) {
                            (void)TrackControl(ctrl, local, NULL);
                            theme_bg_pop(&saved_bg);
                            m->scroll_top = (int)GetControlValue(ctrl);
                            gal_paint_list(&ui);
                        } else {
                            (void)TrackControl(ctrl, local, sc_upp);
                            theme_bg_pop(&saved_bg);
                        }
                    } else if (ref >= 100 && ref < 100 + kGalPerPage) {
                        int slot = (int)(ref - 100);
                        int pidx = ui.param_page * kGalPerPage + slot;
                        SpDialogModel *d = &m->dlg;
                        if (m->has_filter && d->cmd && pidx >= 0 && pidx < (int)d->param_count) {
                            const SpSchemaParam *p = &d->catalog->params[d->cmd->param_start + d->param_indices[pidx]];
                            ControlActionUPP use_upp = (p->type == SP_PT_RANGE || p->type == SP_PT_INT || p->type == SP_PT_NUMBER) ? sl_upp : NULL;
                            short cpart;
                            theme_bg_push(&saved_bg);
                            cpart = TrackControl(ctrl, local, use_upp);
                            theme_bg_pop(&saved_bg);
                            if (p->type == SP_PT_RANGE || p->type == SP_PT_INT || p->type == SP_PT_NUMBER) {
                                d->values[pidx].num_val = gal_slider_to_param(p, (int)GetControlValue(ctrl));
                                gal_paint_param_value(&ui, slot);
                                ui.dirty_preview = 1;
                                ui.dirty_ticks = TickCount();
                            } else if (p->type == SP_PT_BOOL && cpart) {
                                d->values[pidx].bool_val = !d->values[pidx].bool_val;
                                theme_bg_push(&saved_bg);
                                SetControlValue(ctrl, (short)(d->values[pidx].bool_val ? 1 : 0));
                                theme_bg_pop(&saved_bg);
                                ui.dirty_preview = 1;
                                ui.dirty_ticks = TickCount();
                            } else if (p->type == SP_PT_CHOICE && cpart) {
                                int ci = (int)GetControlValue(ctrl) - 1;
                                if (p->choice_count == 0) {
                                    ci = 0;
                                } else {
                                    if (ci < 0) ci = 0;
                                    if (ci >= (int)p->choice_count) ci = (int)p->choice_count - 1;
                                }
                                d->values[pidx].choice_idx = ci;
                                ui.dirty_preview = 1;
                                ui.dirty_ticks = TickCount();
                            }
                        }
                    } else {
                        short cpart;
                        theme_bg_push(&saved_bg);
                        cpart = TrackControl(ctrl, local, NULL);
                        theme_bg_pop(&saved_bg);
                        if (ref == 1 && cpart) {
                            int ci = (int)GetControlValue(ctrl) - 1;
                            if (ci >= 0 && ci < SP_GALLERY_CAT_COUNT && ci != m->active_category) {
                                (void)sp_gallery_select_category(m, ci);
                                ui.param_page = 0;
                                gal_update_scrollbar(&ui);
                                gal_build_param_controls(&ui);
                                InvalRect(&win_b);
                                ui.dirty_preview = 1;
                                ui.dirty_ticks = TickCount();
                            }
                        } else if (ref == 10 && cpart) {
                            m->preview_enabled = !m->preview_enabled;
                            m->dlg.preview_enabled = m->preview_enabled;
                            theme_bg_push(&saved_bg);
                            SetControlValue(ctrl, (short)(m->preview_enabled ? 1 : 0));
                            theme_bg_pop(&saved_bg);
                            gal_flush_preview(&ui);
                        } else if (ref == 11 && cpart && ui.param_page > 0) {
                            ui.param_page--;
                            gal_build_param_controls(&ui);
                            InvalRect(&win_b);
                        } else if (ref == 12 && cpart && ui.param_page + 1 < ui.param_page_count) {
                            ui.param_page++;
                            gal_build_param_controls(&ui);
                            InvalRect(&win_b);
                        } else if (ref == 13 && cpart) {
                            sp_gallery_reset_current(m);
                            gal_build_param_controls(&ui);
                            InvalRect(&win_b);
                            ui.dirty_preview = 1;
                            ui.dirty_ticks = TickCount();
                        } else if (ref == 14 && cpart) {
                            accepted = 0; done = 1;
                        } else if (ref == 15 && cpart) {
                            accepted = 1; done = 1;
                        }
                    }
                } else {
                    int row = sp_gallery_hit_list_row(local.h, local.v,
                                                      kGalListX, kGalListX + kGalListW,
                                                      kGalListY, kGalListY + kGalListH,
                                                      kGalRowH, m->scroll_top, m->list_count);
                    if (row >= 0 && row != m->selected_list_idx) {
                        (void)sp_gallery_select_filter(m, row);
                        ui.param_page = 0;
                        gal_build_param_controls(&ui);
                        InvalRect(&win_b);
                        ui.dirty_preview = 1;
                        ui.dirty_ticks = TickCount();
                    }
                }
            }
        }
    }

    s_live_gal = NULL;
    if (sl_upp) DisposeControlActionUPP(sl_upp);
    if (sc_upp) DisposeControlActionUPP(sc_upp);
    /* Only clear preview on Cancel/close; OK commits via record_edit which clears preview. */
    if (!accepted && ui.preview_sent && cb && cb->on_preview_clear) {
        cb->on_preview_clear(cb->user);
    }
    gal_dispose_param_controls(&ui);
    KillControls(ui.win);
    if (ui.cat_menu) { DeleteMenu(kGalCatMenuId); DisposeMenu(ui.cat_menu); }
    DisposeWindow(ui.win);
    sp_state_modal_exit(st);
    SetPort(saved_port);
    if (cb && cb->on_update) {
        EventRecord uev;
        int guard = 0;
        while (guard++ < 16 && GetNextEvent(updateMask, &uev)) {
            WindowPtr uw = (WindowPtr)uev.message;
            if (uw) cb->on_update(cb->user, uw);
        }
        SetPort(saved_port);
    }
    return accepted && m->has_filter;
}

#endif /* !SP_HOST_TEST */
