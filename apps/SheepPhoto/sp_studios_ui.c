#include "sp_studios_ui.h"

#if !defined(SP_HOST_TEST)

#include "LabKit.h"
#include "LabSave.h"
#include "Platinum.h"
#include "shui_dialog.h"
#include "sp_dialog.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern pascal LONGINT CreateNewWindow(UInt32 windowClass, UInt32 attributes,
                                      const Rect *contentBounds, WindowPtr *outWindow);
extern pascal LONGINT SetThemeWindowBackground(WindowPtr inWindow, short inBrush,
                                               Boolean inUpdate);
extern pascal LONGINT SetThemeBackground(short inBrush, short inDepth,
                                         Boolean inColorDev);
extern pascal LONGINT GetThemeBrushAsColor(short inBrush, short inDepth,
                                           Boolean inColorDev, RGBColor *outColor);
extern pascal OSErr SetControlData(ControlHandle inControl, short inPart,
                                   OSType inTagName, Size inSize, const void *inData);

static void apply_theme_bg_color(unsigned long bg)
{
    RGBColor bg_rgb;
    if (SetThemeBackground(1 /* kThemeBrushDialogBackgroundActive */, 32, true) == 0) {
        ForeColor(blackColor);
        return;
    }
    if (GetThemeBrushAsColor(1, 32, true, &bg_rgb) != 0) {
        bg_rgb.red   = (unsigned short)(((bg >> 16) & 0xFFu) * 257u);
        bg_rgb.green = (unsigned short)(((bg >> 8) & 0xFFu) * 257u);
        bg_rgb.blue  = (unsigned short)((bg & 0xFFu) * 257u);
    }
    ForeColor(blackColor);
    RGBBackColor(&bg_rgb);
}

static void theme_bg_push(RGBColor *saved_bg, unsigned long bg)
{
    GetBackColor(saved_bg);
    apply_theme_bg_color(bg);
}

static void theme_bg_pop(RGBColor *saved_bg)
{
    RGBBackColor(saved_bg);
    ForeColor(blackColor);
}

static void draw_controls_on_theme_bg(WindowPtr win, unsigned long bg)
{
    RGBColor saved_bg;
    if (!win) return;
    theme_bg_push(&saved_bg, bg);
    DrawControls(win);
    theme_bg_pop(&saved_bg);
}

enum {
    kModalClass      = 4u, /* SHUI_DLG_MODAL_CLASS */
    kDefaultBtnTag   = 0x64666c74L /* 'dflt' */,
    kCtrlCheckBox    = SP_CTRL_CHECK_BOX,
    kCtrlPushButton  = SP_CTRL_PUSH_BUTTON,
    kCtrlSlider      = SP_CTRL_SLIDER,
    kCtrlPopupButton = SP_CTRL_POPUP_BUTTON,
    kFxPreviewDelay  = 9u /* ~150 ms at 60 Hz ticks */
};

static int clamp_int(int v, int lo, int hi)
{
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static void center_modal_rect(int w, int h, Rect *out)
{
    Rect screen = qd.screenBits.bounds;
    if (h > SHUI_DIALOG_MAX_H) h = SHUI_DIALOG_MAX_H;
    if (w > SHUI_DIALOG_MAX_W) w = SHUI_DIALOG_MAX_W;
    SetRect(out,
            (short)((screen.right - w) / 2),
            (short)((screen.bottom - h + 24) / 2),
            (short)((screen.right + w) / 2),
            (short)((screen.bottom + h + 24) / 2));
    if (out->top < 42) OffsetRect(out, 0, (short)(42 - out->top));
}

static void drain_updates(GrafPtr saved_port, const SpStudiosCallbacks *cb)
{
    EventRecord uev;
    int guard = 0;
    SetPort(saved_port);
    if (!cb || !cb->on_update) return;
    while (guard++ < 16 && GetNextEvent(updateMask, &uev)) {
        WindowPtr uw = (WindowPtr)uev.message;
        if (uw) cb->on_update(cb->user, uw);
    }
    SetPort(saved_port);
}

static MenuHandle make_popup_menu(short menu_id, const char *const *items, int count)
{
    MenuHandle mh;
    Str255 t;
    int i;
    LabPString(t, "");
    mh = NewMenu(menu_id, t);
    if (!mh) return NULL;
    for (i = 0; i < count; ++i) {
        LabPString(t, items[i] ? items[i] : "");
        AppendMenu(mh, (ConstStr255Param)"\001 ");
        SetMenuItemText(mh, (short)(i + 1), t);
    }
    InsertMenu(mh, -1);
    return mh;
}

static ControlHandle make_popup_ctrl(WindowPtr win, const Rect *r, short menu_id,
                                     MenuHandle mh, int item_count,
                                     int sel_0based, long ref)
{
    RGBColor saved_bg;
    ControlHandle ctrl;
    theme_bg_push(&saved_bg, LabSurface());
    ctrl = NewControl(win, r, (ConstStr255Param)"\000", true,
                      0, menu_id, 0, kCtrlPopupButton, ref);
    if (ctrl && mh) {
        (void)SetControlData(ctrl, 0, 'mhan', sizeof(MenuHandle), &mh);
        SetControlMaximum(ctrl, (short)item_count);
        SetControlValue(ctrl, (short)(clamp_int(sel_0based, 0, item_count - 1) + 1));
    }
    theme_bg_pop(&saved_bg);
    return ctrl;
}

static ControlHandle make_slider_ctrl(WindowPtr win, const Rect *r,
                                      int val, int vmin, int vmax, long ref)
{
    RGBColor saved_bg;
    ControlHandle ctrl;
    int clamped = clamp_int(val, vmin, vmax);
    theme_bg_push(&saved_bg, LabSurface());
    ctrl = NewControl(win, r, (ConstStr255Param)"\000", true,
                      (short)clamped, (short)vmin, (short)vmax,
                      kCtrlSlider, ref);
    if (ctrl) {
        SetControlMinimum(ctrl, (short)vmin);
        SetControlMaximum(ctrl, (short)vmax);
        SetControlValue(ctrl, (short)clamped);
    }
    theme_bg_pop(&saved_bg);
    return ctrl;
}

static void dispose_popup_menu(short menu_id, MenuHandle *io_mh)
{
    if (io_mh && *io_mh) {
        DeleteMenu(menu_id);
        DisposeMenu(*io_mh);
        *io_mh = NULL;
    }
}

static void set_te_str(TEHandle te, const char *s)
{
    if (!te) return;
    if (!s) s = "";
    TESetText((Ptr)s, (long)strlen(s), te);
}

static void get_te_str(TEHandle te, char *out, size_t cap)
{
    long len;
    Handle ch;
    if (!out || cap == 0u) return;
    out[0] = '\0';
    if (!te) return;
    len = (*te)->teLength;
    if (len < 0) len = 0;
    if ((size_t)len >= cap) len = (long)(cap - 1u);
    ch = (*te)->hText;
    if (ch && *ch && len > 0) {
        memcpy(out, *ch, (size_t)len);
    }
    out[len] = '\0';
}

static void set_te_int(TEHandle te, int v)
{
    char buf[24];
    snprintf(buf, sizeof(buf), "%d", v);
    set_te_str(te, buf);
}

static void set_te_x100(TEHandle te, int32_t v_x100, int unit)
{
    char buf[24];
    if (unit == SP_UNIT_PX) {
        snprintf(buf, sizeof(buf), "%d", (int)((v_x100 + 50) / 100));
    } else {
        int32_t mag = (v_x100 < 0) ? -v_x100 : v_x100;
        snprintf(buf, sizeof(buf), "%ld.%02ld",
                 (long)(v_x100 / 100), (long)(mag % 100));
    }
    set_te_str(te, buf);
}

static int32_t parse_x100(const char *s, int unit)
{
    const char *p = s;
    int32_t whole = 0;
    int32_t frac = 0;
    int fdigits = 0;
    if (!p) return 100;
    while (*p == ' ' || *p == '\t') ++p;
    while (*p >= '0' && *p <= '9') {
        if (whole < 100000) whole = whole * 10 + (int32_t)(*p - '0');
        ++p;
    }
    if (unit != SP_UNIT_PX && *p == '.') {
        ++p;
        while (*p >= '0' && *p <= '9' && fdigits < 2) {
            frac = frac * 10 + (int32_t)(*p - '0');
            ++fdigits;
            ++p;
        }
        if (fdigits == 1) frac *= 10;
    }
    return whole * 100 + frac;
}

static void paint_te_box(TEHandle te, int x, int y, int w, int h, int focused)
{
    unsigned long fg = LabText();
    Rect r;
    SetRect(&r, (short)x, (short)y, (short)(x + w), (short)(y + h));
    bevel(x, y, w, h, paper, 0);
    color(fg);
    InsetRect(&r, 1, 1);
    EraseRect(&r);
    if (te) {
        TextFont(3);
        TextSize(10);
        TextFace(normal);
        TEUpdate(&r, te);
    }
    if (focused) {
        SetRect(&r, (short)(x - 1), (short)(y - 1), (short)(x + w + 1), (short)(y + h + 1));
        color(0x2266CCu);
        FrameRect(&r);
        color(fg);
    }
}

static void paint_swatch(int x, int y, int w, int h, const uint8_t rgba[4])
{
    unsigned long rgb = ((unsigned long)rgba[0] << 16) |
                        ((unsigned long)rgba[1] << 8) |
                        (unsigned long)rgba[2];
    bevel(x, y, w, h, rgb, 1);
    color(LabText());
}

static void fmt_kib_human(uint64_t kib, char *out, size_t cap)
{
    char nbuf[24];
    if (kib >= 1024u) {
        uint64_t mib_x10 = (kib * 10u + 512u) / 1024u;
        char wbuf[24];
        sp_fmt_u64(wbuf, mib_x10 / 10u);
        snprintf(out, cap, "%s.%u MiB", wbuf, (unsigned)(mib_x10 % 10u));
    } else {
        sp_fmt_u64(nbuf, kib);
        snprintf(out, cap, "%s KiB", nbuf);
    }
}

static void paint_footer_divider(int w, int y)
{
    boxFill(0, y, w, 1, shade);
    boxFill(0, y + 1, w, 1, paper);
}

static TEHandle create_single_line_te(int x, int y, int w, int h)
{
    Rect dr, vr;
    SetRect(&dr, (short)(x + 4), (short)(y + 3), (short)(x + w - 4), (short)(y + h - 2));
    vr = dr;
    TextFont(3);
    TextSize(10);
    TextFace(normal);
    return TENew(&dr, &vr);
}

/* ========================================================================= */
/* 1. New Document Studio (File > New...)                                    */
/* ========================================================================= */

typedef struct {
    WindowPtr     win;
    SpNewDocModel *m;
    TEHandle      te_name;
    TEHandle      te_w;
    TEHandle      te_h;
    int           active_te; /* 0=name, 1=w, 2=h */
    MenuHandle    m_preset;
    MenuHandle    m_unit;
    MenuHandle    m_dpi;
    MenuHandle    m_bg;
    ControlHandle pop_preset;
    ControlHandle pop_unit;
    ControlHandle pop_dpi;
    ControlHandle pop_bg;
    ControlHandle btn_cancel;
    ControlHandle btn_ok;
} SpNewDocUi;

static SpNewDocUi s_nd_ui;

static void nd_pull_fields(void)
{
    char buf[SP_STUDIOS_DOC_NAME_MAX];
    get_te_str(s_nd_ui.te_name, s_nd_ui.m->name, sizeof(s_nd_ui.m->name));
    get_te_str(s_nd_ui.te_w, buf, sizeof(buf));
    s_nd_ui.m->width_x100 = parse_x100(buf, s_nd_ui.m->unit);
    get_te_str(s_nd_ui.te_h, buf, sizeof(buf));
    s_nd_ui.m->height_x100 = parse_x100(buf, s_nd_ui.m->unit);
}

static void nd_paint_readout(void)
{
    unsigned long bg = LabSurface();
    unsigned long fg = LabText();
    char line[96];
    char kbuf[36];
    int pw = 1, ph = 1;
    nd_pull_fields();
    sp_studios_newdoc_px_dims(s_nd_ui.m, &pw, &ph);
    fmt_kib_human(sp_imgsize_est_kib(pw, ph), kbuf, sizeof(kbuf));
    boxFill(14, 192, 332, 22, bg);
    color(fg);
    font(9, normal, fg);
    snprintf(line, sizeof(line), "Pixels: %d x %d px   (%s RGBA)", pw, ph, kbuf);
    clipped(14, 206, 332, line);
}

static void nd_paint(void)
{
    unsigned long bg = LabSurface();
    unsigned long fg = LabText();
    boxFill(0, 0, 360, 268, bg);
    color(fg);
    font(9, bold, fg);
    label(14, 28, "Preset:");
    label(14, 58, "Name:");
    label(14, 92, "Width:");
    label(14, 122, "Height:");
    label(210, 92, "Units:");
    label(210, 122, "DPI:");
    label(14, 158, "Background:");
    paint_te_box(s_nd_ui.te_name, 88, 44, 256, 20, s_nd_ui.active_te == 0);
    paint_te_box(s_nd_ui.te_w, 88, 78, 108, 20, s_nd_ui.active_te == 1);
    paint_te_box(s_nd_ui.te_h, 88, 108, 108, 20, s_nd_ui.active_te == 2);
    paint_swatch(258, 142, 34, 20, s_nd_ui.m->bg_rgba);
    nd_paint_readout();
    paint_footer_divider(360, 222);
    draw_controls_on_theme_bg(s_nd_ui.win, bg);
}

static void nd_set_focus(int idx)
{
    if (s_nd_ui.active_te == idx) return;
    if (s_nd_ui.active_te == 0 && s_nd_ui.te_name) TEDeactivate(s_nd_ui.te_name);
    else if (s_nd_ui.active_te == 1 && s_nd_ui.te_w) TEDeactivate(s_nd_ui.te_w);
    else if (s_nd_ui.active_te == 2 && s_nd_ui.te_h) TEDeactivate(s_nd_ui.te_h);
    s_nd_ui.active_te = idx;
    if (idx == 0 && s_nd_ui.te_name) TEActivate(s_nd_ui.te_name);
    else if (idx == 1 && s_nd_ui.te_w) TEActivate(s_nd_ui.te_w);
    else if (idx == 2 && s_nd_ui.te_h) TEActivate(s_nd_ui.te_h);
    paint_te_box(s_nd_ui.te_name, 88, 44, 256, 20, idx == 0);
    paint_te_box(s_nd_ui.te_w, 88, 78, 108, 20, idx == 1);
    paint_te_box(s_nd_ui.te_h, 88, 108, 108, 20, idx == 2);
}

static int dpi_to_idx(int dpi)
{
    if (dpi >= 225) return 2;
    if (dpi >= 110) return 1;
    return 0;
}

static int idx_to_dpi(int idx)
{
    static const int kDpis[3] = { 72, 150, 300 };
    return kDpis[clamp_int(idx, 0, 2)];
}

int sp_studios_ui_new_doc_mac(SpNewDocModel *m, SpAppState *st,
                              const SpStudiosCallbacks *cb)
{
    static const char *const kUnits[3] = { "px", "in", "cm" };
    static const char *const kDpis[3]  = { "72", "150", "300" };
    static const char *const kBgs[4]   = { "White", "Black", "Transparent", "Background" };
    const char *presets[SP_NEWDOC_PRESET_COUNT];
    Rect wr, cr;
    Str255 t;
    GrafPtr saved_port;
    Boolean is_def = true;
    EventRecord ev;
    int i, done = 0, accepted = 0;

    if (!m || !st) return 0;
    memset(&s_nd_ui, 0, sizeof(s_nd_ui));
    s_nd_ui.m = m;
    for (i = 0; i < SP_NEWDOC_PRESET_COUNT; ++i) {
        presets[i] = sp_studios_newdoc_preset_label(i);
    }

    center_modal_rect(360, 268, &wr);
    GetPort(&saved_port);
    sp_state_modal_enter(st);
    if (CreateNewWindow(kModalClass, 0u, &wr, &s_nd_ui.win) != 0 || !s_nd_ui.win) {
        sp_state_modal_exit(st);
        SetPort(saved_port);
        return 0;
    }
    LabPString(t, "New Document");
    SetWTitle(s_nd_ui.win, t);
    (void)SetThemeWindowBackground(s_nd_ui.win, 1, true);
    SetPort(s_nd_ui.win);

    s_nd_ui.m_preset = make_popup_menu(SP_STUDIOS_POPUP_NEWDOC_PRESET, presets, SP_NEWDOC_PRESET_COUNT);
    s_nd_ui.m_unit   = make_popup_menu(SP_STUDIOS_POPUP_NEWDOC_UNIT, kUnits, 3);
    s_nd_ui.m_dpi    = make_popup_menu(SP_STUDIOS_POPUP_NEWDOC_DPI, kDpis, 3);
    s_nd_ui.m_bg     = make_popup_menu(SP_STUDIOS_POPUP_NEWDOC_BG, kBgs, 4);

    SetRect(&cr, 88, 12, 344, 34);
    s_nd_ui.pop_preset = make_popup_ctrl(s_nd_ui.win, &cr, SP_STUDIOS_POPUP_NEWDOC_PRESET,
                                         s_nd_ui.m_preset, SP_NEWDOC_PRESET_COUNT, m->preset, 1);
    SetRect(&cr, 256, 76, 344, 98);
    s_nd_ui.pop_unit = make_popup_ctrl(s_nd_ui.win, &cr, SP_STUDIOS_POPUP_NEWDOC_UNIT,
                                       s_nd_ui.m_unit, 3, m->unit, 2);
    SetRect(&cr, 256, 106, 344, 128);
    s_nd_ui.pop_dpi = make_popup_ctrl(s_nd_ui.win, &cr, SP_STUDIOS_POPUP_NEWDOC_DPI,
                                      s_nd_ui.m_dpi, 3, dpi_to_idx(m->dpi), 3);
    SetRect(&cr, 88, 141, 246, 163);
    s_nd_ui.pop_bg = make_popup_ctrl(s_nd_ui.win, &cr, SP_STUDIOS_POPUP_NEWDOC_BG,
                                     s_nd_ui.m_bg, 4, m->bg, 4);

    LabPString(t, "Cancel");
    SetRect(&cr, 206, 232, 270, 254);
    s_nd_ui.btn_cancel = NewControl(s_nd_ui.win, &cr, t, true, 0, 0, 1, kCtrlPushButton, 10);
    LabPString(t, "OK");
    SetRect(&cr, 280, 232, 344, 254);
    s_nd_ui.btn_ok = NewControl(s_nd_ui.win, &cr, t, true, 0, 0, 1, kCtrlPushButton, 11);
    if (s_nd_ui.btn_ok) {
        (void)SetControlData(s_nd_ui.btn_ok, 0, kDefaultBtnTag, sizeof(Boolean), &is_def);
    }

    s_nd_ui.te_name = create_single_line_te(88, 44, 256, 20);
    s_nd_ui.te_w    = create_single_line_te(88, 78, 108, 20);
    s_nd_ui.te_h    = create_single_line_te(88, 108, 108, 20);
    set_te_str(s_nd_ui.te_name, m->name);
    set_te_x100(s_nd_ui.te_w, m->width_x100, m->unit);
    set_te_x100(s_nd_ui.te_h, m->height_x100, m->unit);
    s_nd_ui.active_te = 1;
    if (s_nd_ui.te_w) { TEActivate(s_nd_ui.te_w); TESetSelect(0, 32767, s_nd_ui.te_w); }

    ShowWindow(s_nd_ui.win);
    SelectWindow(s_nd_ui.win);

    while (!done) {
        unsigned delay = 4u;
        TEHandle act = (s_nd_ui.active_te == 0) ? s_nd_ui.te_name :
                       (s_nd_ui.active_te == 1) ? s_nd_ui.te_w : s_nd_ui.te_h;
        if (act) TEIdle(act);
        if (cb && cb->on_cooperative_idle) {
            delay = cb->on_cooperative_idle(cb->user);
            if (delay == 0u || delay > 15u) delay = 2u;
        }
        if (!WaitNextEvent(everyEvent, &ev, delay, NULL)) continue;
        if (ev.what == updateEvt) {
            WindowPtr uw = (WindowPtr)ev.message;
            if (uw == s_nd_ui.win) {
                SetPort(s_nd_ui.win);
                BeginUpdate(s_nd_ui.win);
                nd_paint();
                EndUpdate(s_nd_ui.win);
            } else if (uw && cb && cb->on_update) {
                cb->on_update(cb->user, uw);
            }
        } else if (ev.what == keyDown || ev.what == autoKey) {
            int ch = ev.message & 0xFF;
            if (ch == 13 || ch == 3) { accepted = 1; done = 1; }
            else if (ch == 27 || ((ev.modifiers & cmdKey) && ch == '.')) { accepted = 0; done = 1; }
            else if (ch == 9) { nd_set_focus((s_nd_ui.active_te + 1) % 3); }
            else if (act) {
                int is_num = (s_nd_ui.active_te != 0);
                int ok = !is_num ? (ch >= 0x20 && ch < 0x7f)
                                 : ((ch >= '0' && ch <= '9') ||
                                    (m->unit != SP_UNIT_PX && ch == '.'));
                if (ok || ch == 8 || (ch >= 28 && ch <= 31)) {
                    SetPort(s_nd_ui.win);
                    TEKey((short)ch, act);
                    nd_paint_readout();
                }
            }
        } else if (ev.what == mouseDown) {
            WindowPtr hit = NULL;
            short part = FindWindow(ev.where, &hit);
            if (hit != s_nd_ui.win) continue;
            if (part == inDrag) {
                Rect dr = qd.screenBits.bounds;
                dr.top += 20;
                DragWindow(s_nd_ui.win, ev.where, &dr);
            } else if (part == inContent) {
                Point local = ev.where;
                ControlHandle ctrl = NULL;
                SetPort(s_nd_ui.win);
                GlobalToLocal(&local);
                if (FindControl(local, s_nd_ui.win, &ctrl) && ctrl) {
                    long ref = GetControlReference(ctrl);
                    RGBColor saved_bg;
                    short cpart;
                    theme_bg_push(&saved_bg, LabSurface());
                    cpart = TrackControl(ctrl, local, NULL);
                    theme_bg_pop(&saved_bg);
                    if (ref == 1 && cpart) {
                        int p = clamp_int((int)GetControlValue(ctrl) - 1, 0, SP_NEWDOC_PRESET_COUNT - 1);
                        sp_studios_newdoc_apply_preset(m, p);
                        set_te_x100(s_nd_ui.te_w, m->width_x100, m->unit);
                        set_te_x100(s_nd_ui.te_h, m->height_x100, m->unit);
                        theme_bg_push(&saved_bg, LabSurface());
                        if (s_nd_ui.pop_unit) SetControlValue(s_nd_ui.pop_unit, (short)(m->unit + 1));
                        if (s_nd_ui.pop_dpi) SetControlValue(s_nd_ui.pop_dpi, (short)(dpi_to_idx(m->dpi) + 1));
                        theme_bg_pop(&saved_bg);
                        paint_te_box(s_nd_ui.te_w, 88, 78, 108, 20, s_nd_ui.active_te == 1);
                        paint_te_box(s_nd_ui.te_h, 88, 108, 108, 20, s_nd_ui.active_te == 2);
                        nd_paint_readout();
                    } else if (ref == 2 && cpart) {
                        int old_px_w, old_px_h;
                        nd_pull_fields();
                        sp_studios_newdoc_px_dims(m, &old_px_w, &old_px_h);
                        m->unit = clamp_int((int)GetControlValue(ctrl) - 1, 0, 2);
                        if (m->unit == SP_UNIT_PX) {
                            m->width_x100 = (int32_t)old_px_w * 100;
                            m->height_x100 = (int32_t)old_px_h * 100;
                        } else if (m->unit == SP_UNIT_IN) {
                            m->width_x100 = (int32_t)(((int64_t)old_px_w * 100 + m->dpi / 2) / m->dpi);
                            m->height_x100 = (int32_t)(((int64_t)old_px_h * 100 + m->dpi / 2) / m->dpi);
                        } else {
                            m->width_x100 = (int32_t)(((int64_t)old_px_w * 254 + m->dpi / 2) / m->dpi);
                            m->height_x100 = (int32_t)(((int64_t)old_px_h * 254 + m->dpi / 2) / m->dpi);
                        }
                        set_te_x100(s_nd_ui.te_w, m->width_x100, m->unit);
                        set_te_x100(s_nd_ui.te_h, m->height_x100, m->unit);
                        paint_te_box(s_nd_ui.te_w, 88, 78, 108, 20, s_nd_ui.active_te == 1);
                        paint_te_box(s_nd_ui.te_h, 88, 108, 108, 20, s_nd_ui.active_te == 2);
                        nd_paint_readout();
                    } else if (ref == 3 && cpart) {
                        m->dpi = idx_to_dpi((int)GetControlValue(ctrl) - 1);
                        nd_paint_readout();
                    } else if (ref == 4 && cpart) {
                        m->bg = clamp_int((int)GetControlValue(ctrl) - 1, 0, 3);
                        if (m->bg == SP_NEWDOC_BG_WHITE) {
                            m->bg_rgba[0] = 255; m->bg_rgba[1] = 255; m->bg_rgba[2] = 255; m->bg_rgba[3] = 255;
                        } else if (m->bg == SP_NEWDOC_BG_BLACK) {
                            m->bg_rgba[0] = 0; m->bg_rgba[1] = 0; m->bg_rgba[2] = 0; m->bg_rgba[3] = 255;
                        }
                        paint_swatch(258, 142, 34, 20, m->bg_rgba);
                    } else if (ref == 10 && cpart) {
                        accepted = 0; done = 1;
                    } else if (ref == 11 && cpart) {
                        accepted = 1; done = 1;
                    }
                } else if (local.h >= 258 && local.h <= 292 && local.v >= 142 && local.v <= 162) {
                    if (cb && cb->pick_color) {
                        RGBColor saved_bg;
                        cb->pick_color(cb->user, "Background Color", m->bg_rgba);
                        m->bg = SP_NEWDOC_BG_BACKGROUND;
                        SetPort(s_nd_ui.win);
                        theme_bg_push(&saved_bg, LabSurface());
                        if (s_nd_ui.pop_bg) SetControlValue(s_nd_ui.pop_bg, (short)(m->bg + 1));
                        theme_bg_pop(&saved_bg);
                        paint_swatch(258, 142, 34, 20, m->bg_rgba);
                    }
                } else if (local.h >= 88 && local.h <= 344 && local.v >= 44 && local.v <= 64) {
                    nd_set_focus(0);
                    if (s_nd_ui.te_name) TEClick(local, (Boolean)((ev.modifiers & shiftKey) != 0), s_nd_ui.te_name);
                } else if (local.h >= 88 && local.h <= 196 && local.v >= 78 && local.v <= 98) {
                    nd_set_focus(1);
                    if (s_nd_ui.te_w) TEClick(local, (Boolean)((ev.modifiers & shiftKey) != 0), s_nd_ui.te_w);
                } else if (local.h >= 88 && local.h <= 196 && local.v >= 108 && local.v <= 128) {
                    nd_set_focus(2);
                    if (s_nd_ui.te_h) TEClick(local, (Boolean)((ev.modifiers & shiftKey) != 0), s_nd_ui.te_h);
                }
            }
        }
    }

    if (accepted) {
        nd_pull_fields();
    }
    if (s_nd_ui.te_name) TEDispose(s_nd_ui.te_name);
    if (s_nd_ui.te_w) TEDispose(s_nd_ui.te_w);
    if (s_nd_ui.te_h) TEDispose(s_nd_ui.te_h);
    KillControls(s_nd_ui.win);
    dispose_popup_menu(SP_STUDIOS_POPUP_NEWDOC_PRESET, &s_nd_ui.m_preset);
    dispose_popup_menu(SP_STUDIOS_POPUP_NEWDOC_UNIT, &s_nd_ui.m_unit);
    dispose_popup_menu(SP_STUDIOS_POPUP_NEWDOC_DPI, &s_nd_ui.m_dpi);
    dispose_popup_menu(SP_STUDIOS_POPUP_NEWDOC_BG, &s_nd_ui.m_bg);
    DisposeWindow(s_nd_ui.win);
    s_nd_ui.win = NULL;
    sp_state_modal_exit(st);
    drain_updates(saved_port, cb);
    return accepted;
}

/* ========================================================================= */
/* 2. Image Size Studio (Image > Image Size...)                              */
/* ========================================================================= */

typedef struct {
    WindowPtr        win;
    SpImageSizeModel *m;
    TEHandle         te_w;
    TEHandle         te_h;
    int              active_te;
    MenuHandle       m_rs;
    ControlHandle    chk_lock;
    ControlHandle    pop_rs;
    ControlHandle    btn_cancel;
    ControlHandle    btn_ok;
} SpImgSizeUi;

static SpImgSizeUi s_is_ui;

static void is_paint_readout(void)
{
    unsigned long bg = LabSurface();
    unsigned long fg = LabText();
    char old_s[36], new_s[36], line[112];
    fmt_kib_human(sp_imgsize_est_kib(s_is_ui.m->orig_w, s_is_ui.m->orig_h), old_s, sizeof(old_s));
    fmt_kib_human(sp_imgsize_est_kib(s_is_ui.m->new_w, s_is_ui.m->new_h), new_s, sizeof(new_s));
    boxFill(14, 14, 316, 26, bg);
    color(fg);
    font(9, bold, fg);
    snprintf(line, sizeof(line), "Pixel Dimensions: %s  (was %s)", new_s, old_s);
    clipped(14, 30, 316, line);
}

static void is_paint(void)
{
    unsigned long bg = LabSurface();
    unsigned long fg = LabText();
    boxFill(0, 0, 344, 238, bg);
    is_paint_readout();
    color(fg);
    font(9, bold, fg);
    label(14, 70, "Width:");
    label(14, 100, "Height:");
    label(182, 70, "px");
    label(182, 100, "px");
    label(14, 162, "Resample:");
    paint_te_box(s_is_ui.te_w, 84, 56, 92, 20, s_is_ui.active_te == 0);
    paint_te_box(s_is_ui.te_h, 84, 86, 92, 20, s_is_ui.active_te == 1);
    paint_footer_divider(344, 192);
    draw_controls_on_theme_bg(s_is_ui.win, bg);
}

static void is_set_focus(int idx)
{
    if (s_is_ui.active_te == idx) return;
    if (s_is_ui.active_te == 0 && s_is_ui.te_w) TEDeactivate(s_is_ui.te_w);
    else if (s_is_ui.active_te == 1 && s_is_ui.te_h) TEDeactivate(s_is_ui.te_h);
    s_is_ui.active_te = idx;
    if (idx == 0 && s_is_ui.te_w) TEActivate(s_is_ui.te_w);
    else if (idx == 1 && s_is_ui.te_h) TEActivate(s_is_ui.te_h);
    paint_te_box(s_is_ui.te_w, 84, 56, 92, 20, idx == 0);
    paint_te_box(s_is_ui.te_h, 84, 86, 92, 20, idx == 1);
}

static void is_sync_from_active_te(void)
{
    char buf[24];
    int v;
    if (s_is_ui.active_te == 0) {
        get_te_str(s_is_ui.te_w, buf, sizeof(buf));
        v = atoi(buf);
        if (v >= 1) {
            sp_imgsize_set_w(s_is_ui.m, v);
            if (s_is_ui.m->constrain_proportions) {
                set_te_int(s_is_ui.te_h, s_is_ui.m->new_h);
                paint_te_box(s_is_ui.te_h, 84, 86, 92, 20, 0);
            }
        }
    } else {
        get_te_str(s_is_ui.te_h, buf, sizeof(buf));
        v = atoi(buf);
        if (v >= 1) {
            sp_imgsize_set_h(s_is_ui.m, v);
            if (s_is_ui.m->constrain_proportions) {
                set_te_int(s_is_ui.te_w, s_is_ui.m->new_w);
                paint_te_box(s_is_ui.te_w, 84, 56, 92, 20, 0);
            }
        }
    }
    is_paint_readout();
}

int sp_studios_ui_image_size_mac(SpImageSizeModel *m, SpAppState *st,
                                 const SpStudiosCallbacks *cb)
{
    const char *rs_labels[SP_RESAMPLE_COUNT];
    Rect wr, cr;
    Str255 t;
    GrafPtr saved_port;
    Boolean is_def = true;
    EventRecord ev;
    int i, done = 0, accepted = 0;

    if (!m || !st) return 0;
    memset(&s_is_ui, 0, sizeof(s_is_ui));
    s_is_ui.m = m;
    for (i = 0; i < SP_RESAMPLE_COUNT; ++i) {
        rs_labels[i] = sp_imgsize_resample_label(i);
    }

    center_modal_rect(344, 238, &wr);
    GetPort(&saved_port);
    sp_state_modal_enter(st);
    if (CreateNewWindow(kModalClass, 0u, &wr, &s_is_ui.win) != 0 || !s_is_ui.win) {
        sp_state_modal_exit(st);
        SetPort(saved_port);
        return 0;
    }
    LabPString(t, "Image Size");
    SetWTitle(s_is_ui.win, t);
    (void)SetThemeWindowBackground(s_is_ui.win, 1, true);
    SetPort(s_is_ui.win);

    LabPString(t, "Constrain Proportions");
    SetRect(&cr, 84, 118, 280, 136);
    s_is_ui.chk_lock = NewControl(s_is_ui.win, &cr, t, true,
                                  (short)(m->constrain_proportions ? 1 : 0),
                                  0, 1, kCtrlCheckBox, 1);

    s_is_ui.m_rs = make_popup_menu(SP_STUDIOS_POPUP_IMGSIZE_RS, rs_labels, SP_RESAMPLE_COUNT);
    SetRect(&cr, 84, 146, 290, 168);
    s_is_ui.pop_rs = make_popup_ctrl(s_is_ui.win, &cr, SP_STUDIOS_POPUP_IMGSIZE_RS,
                                     s_is_ui.m_rs, SP_RESAMPLE_COUNT, m->resample, 2);

    LabPString(t, "Cancel");
    SetRect(&cr, 190, 202, 254, 224);
    s_is_ui.btn_cancel = NewControl(s_is_ui.win, &cr, t, true, 0, 0, 1, kCtrlPushButton, 10);
    LabPString(t, "OK");
    SetRect(&cr, 264, 202, 328, 224);
    s_is_ui.btn_ok = NewControl(s_is_ui.win, &cr, t, true, 0, 0, 1, kCtrlPushButton, 11);
    if (s_is_ui.btn_ok) {
        (void)SetControlData(s_is_ui.btn_ok, 0, kDefaultBtnTag, sizeof(Boolean), &is_def);
    }

    s_is_ui.te_w = create_single_line_te(84, 56, 92, 20);
    s_is_ui.te_h = create_single_line_te(84, 86, 92, 20);
    set_te_int(s_is_ui.te_w, m->new_w);
    set_te_int(s_is_ui.te_h, m->new_h);
    s_is_ui.active_te = 0;
    if (s_is_ui.te_w) { TEActivate(s_is_ui.te_w); TESetSelect(0, 32767, s_is_ui.te_w); }

    ShowWindow(s_is_ui.win);
    SelectWindow(s_is_ui.win);

    while (!done) {
        unsigned delay = 4u;
        TEHandle act = (s_is_ui.active_te == 0) ? s_is_ui.te_w : s_is_ui.te_h;
        if (act) TEIdle(act);
        if (cb && cb->on_cooperative_idle) {
            delay = cb->on_cooperative_idle(cb->user);
            if (delay == 0u || delay > 15u) delay = 2u;
        }
        if (!WaitNextEvent(everyEvent, &ev, delay, NULL)) continue;
        if (ev.what == updateEvt) {
            WindowPtr uw = (WindowPtr)ev.message;
            if (uw == s_is_ui.win) {
                SetPort(s_is_ui.win);
                BeginUpdate(s_is_ui.win);
                is_paint();
                EndUpdate(s_is_ui.win);
            } else if (uw && cb && cb->on_update) {
                cb->on_update(cb->user, uw);
            }
        } else if (ev.what == keyDown || ev.what == autoKey) {
            int ch = ev.message & 0xFF;
            if (ch == 13 || ch == 3) { accepted = 1; done = 1; }
            else if (ch == 27 || ((ev.modifiers & cmdKey) && ch == '.')) { accepted = 0; done = 1; }
            else if (ch == 9) { is_set_focus(s_is_ui.active_te ? 0 : 1); }
            else if (act && ((ch >= '0' && ch <= '9') || ch == 8 || (ch >= 28 && ch <= 31))) {
                SetPort(s_is_ui.win);
                TEKey((short)ch, act);
                is_sync_from_active_te();
            }
        } else if (ev.what == mouseDown) {
            WindowPtr hit = NULL;
            short part = FindWindow(ev.where, &hit);
            if (hit != s_is_ui.win) continue;
            if (part == inDrag) {
                Rect dr = qd.screenBits.bounds;
                dr.top += 20;
                DragWindow(s_is_ui.win, ev.where, &dr);
            } else if (part == inContent) {
                Point local = ev.where;
                ControlHandle ctrl = NULL;
                SetPort(s_is_ui.win);
                GlobalToLocal(&local);
                if (FindControl(local, s_is_ui.win, &ctrl) && ctrl) {
                    long ref = GetControlReference(ctrl);
                    RGBColor saved_bg;
                    short cpart;
                    theme_bg_push(&saved_bg, LabSurface());
                    cpart = TrackControl(ctrl, local, NULL);
                    theme_bg_pop(&saved_bg);
                    if (ref == 1 && cpart) {
                        m->constrain_proportions = !m->constrain_proportions;
                        theme_bg_push(&saved_bg, LabSurface());
                        SetControlValue(ctrl, (short)(m->constrain_proportions ? 1 : 0));
                        theme_bg_pop(&saved_bg);
                        is_sync_from_active_te();
                    } else if (ref == 2 && cpart) {
                        m->resample = clamp_int((int)GetControlValue(ctrl) - 1, 0, SP_RESAMPLE_COUNT - 1);
                    } else if (ref == 10 && cpart) {
                        accepted = 0; done = 1;
                    } else if (ref == 11 && cpart) {
                        accepted = 1; done = 1;
                    }
                } else if (local.h >= 84 && local.h <= 176 && local.v >= 56 && local.v <= 76) {
                    is_set_focus(0);
                    if (s_is_ui.te_w) TEClick(local, (Boolean)((ev.modifiers & shiftKey) != 0), s_is_ui.te_w);
                } else if (local.h >= 84 && local.h <= 176 && local.v >= 86 && local.v <= 106) {
                    is_set_focus(1);
                    if (s_is_ui.te_h) TEClick(local, (Boolean)((ev.modifiers & shiftKey) != 0), s_is_ui.te_h);
                }
            }
        }
    }

    if (accepted) {
        is_sync_from_active_te();
    }
    if (s_is_ui.te_w) TEDispose(s_is_ui.te_w);
    if (s_is_ui.te_h) TEDispose(s_is_ui.te_h);
    KillControls(s_is_ui.win);
    dispose_popup_menu(SP_STUDIOS_POPUP_IMGSIZE_RS, &s_is_ui.m_rs);
    DisposeWindow(s_is_ui.win);
    s_is_ui.win = NULL;
    sp_state_modal_exit(st);
    drain_updates(saved_port, cb);
    return accepted;
}

/* ========================================================================= */
/* 3. Export / Save for Web Studio (File > Export...)                        */
/* ========================================================================= */

typedef struct {
    WindowPtr     win;
    SpExportModel *m;
    MenuHandle    m_fmt;
    ControlHandle pop_fmt;
    ControlHandle sld_q;
    ControlHandle chk_lossless;
    ControlHandle chk_psb;
    ControlHandle btn_cancel;
    ControlHandle btn_ok;
} SpExportUi;

static SpExportUi s_ex_ui;

static void ex_sync_visibility(void)
{
    GrafPtr saved_port;
    RGBColor saved_bg;
    int f = s_ex_ui.m->fmt;
    int show_q = (f == SP_EXPORT_JPEG || f == SP_EXPORT_WEBP);
    int show_ll = (f == SP_EXPORT_WEBP);
    int show_psb = (f == SP_EXPORT_PSD);
    if (!s_ex_ui.win) return;
    GetPort(&saved_port);
    SetPort(s_ex_ui.win);
    theme_bg_push(&saved_bg, LabSurface());
    if (s_ex_ui.sld_q) { if (show_q) ShowControl(s_ex_ui.sld_q); else HideControl(s_ex_ui.sld_q); }
    if (s_ex_ui.chk_lossless) { if (show_ll) ShowControl(s_ex_ui.chk_lossless); else HideControl(s_ex_ui.chk_lossless); }
    if (s_ex_ui.chk_psb) { if (show_psb) ShowControl(s_ex_ui.chk_psb); else HideControl(s_ex_ui.chk_psb); }
    theme_bg_pop(&saved_bg);
    SetPort(saved_port);
}

static void ex_paint(void)
{
    unsigned long bg = LabSurface();
    unsigned long fg = LabText();
    char buf[48];
    int f = s_ex_ui.m->fmt;
    boxFill(0, 0, 328, 204, bg);
    color(fg);
    font(9, bold, fg);
    label(14, 34, "Format:");
    if (f == SP_EXPORT_JPEG || f == SP_EXPORT_WEBP) {
        label(14, 78, "Quality:");
        font(9, normal, fg);
        snprintf(buf, sizeof(buf), "%d%%", s_ex_ui.m->quality);
        label(272, 78, buf);
    } else if (f == SP_EXPORT_PNG || f == SP_EXPORT_TIFF) {
        font(9, normal, fg);
        clipped(14, 78, 296, "Lossless export (full color and alpha preserved).");
    } else if (f == SP_EXPORT_PSD) {
        font(9, normal, fg);
        clipped(14, 78, 296, "Layered Photoshop document export.");
    }
    paint_footer_divider(328, 158);
    draw_controls_on_theme_bg(s_ex_ui.win, bg);
}

static pascal void ex_slider_cb(ControlHandle ctrl, short part)
{
    (void)part;
    if (!ctrl || !s_ex_ui.m) return;
    s_ex_ui.m->quality = clamp_int((int)GetControlValue(ctrl), 1, 100);
    {
        unsigned long bg = LabSurface();
        unsigned long fg = LabText();
        char buf[16];
        SetPort(s_ex_ui.win);
        boxFill(268, 66, 48, 18, bg);
        color(fg);
        font(9, normal, fg);
        snprintf(buf, sizeof(buf), "%d%%", s_ex_ui.m->quality);
        label(272, 78, buf);
        apply_theme_bg_color(bg);
    }
}

int sp_studios_ui_export_mac(SpExportModel *m, SpAppState *st,
                             const SpStudiosCallbacks *cb)
{
    const char *fmts[SP_EXPORT_COUNT];
    Rect wr, cr;
    Str255 t;
    GrafPtr saved_port;
    Boolean is_def = true;
    EventRecord ev;
    int i, done = 0, accepted = 0;

    if (!m || !st) return 0;
    memset(&s_ex_ui, 0, sizeof(s_ex_ui));
    s_ex_ui.m = m;
    for (i = 0; i < SP_EXPORT_COUNT; ++i) {
        fmts[i] = sp_studios_export_label(i);
    }

    center_modal_rect(328, 204, &wr);
    GetPort(&saved_port);
    sp_state_modal_enter(st);
    if (CreateNewWindow(kModalClass, 0u, &wr, &s_ex_ui.win) != 0 || !s_ex_ui.win) {
        sp_state_modal_exit(st);
        SetPort(saved_port);
        return 0;
    }
    LabPString(t, "Export / Save for Web");
    SetWTitle(s_ex_ui.win, t);
    (void)SetThemeWindowBackground(s_ex_ui.win, 1, true);
    SetPort(s_ex_ui.win);

    s_ex_ui.m_fmt = make_popup_menu(SP_STUDIOS_POPUP_EXPORT_FMT, fmts, SP_EXPORT_COUNT);
    SetRect(&cr, 80, 18, 224, 40);
    s_ex_ui.pop_fmt = make_popup_ctrl(s_ex_ui.win, &cr, SP_STUDIOS_POPUP_EXPORT_FMT,
                                      s_ex_ui.m_fmt, SP_EXPORT_COUNT, m->fmt, 1);

    SetRect(&cr, 80, 64, 260, 82);
    s_ex_ui.sld_q = make_slider_ctrl(s_ex_ui.win, &cr, m->quality, 1, 100, 2);

    LabPString(t, "Lossless WebP");
    SetRect(&cr, 80, 98, 240, 116);
    s_ex_ui.chk_lossless = NewControl(s_ex_ui.win, &cr, t, true,
                                      (short)(m->lossless ? 1 : 0), 0, 1, kCtrlCheckBox, 3);

    LabPString(t, "Force PSB (large document)");
    SetRect(&cr, 80, 98, 290, 116);
    s_ex_ui.chk_psb = NewControl(s_ex_ui.win, &cr, t, true,
                                 (short)(m->force_psb ? 1 : 0), 0, 1, kCtrlCheckBox, 4);

    LabPString(t, "Cancel");
    SetRect(&cr, 174, 168, 238, 190);
    s_ex_ui.btn_cancel = NewControl(s_ex_ui.win, &cr, t, true, 0, 0, 1, kCtrlPushButton, 10);
    LabPString(t, "Export...");
    SetRect(&cr, 248, 168, 314, 190);
    s_ex_ui.btn_ok = NewControl(s_ex_ui.win, &cr, t, true, 0, 0, 1, kCtrlPushButton, 11);
    if (s_ex_ui.btn_ok) {
        (void)SetControlData(s_ex_ui.btn_ok, 0, kDefaultBtnTag, sizeof(Boolean), &is_def);
    }

    ex_sync_visibility();
    ShowWindow(s_ex_ui.win);
    SelectWindow(s_ex_ui.win);

    while (!done) {
        unsigned delay = 4u;
        if (cb && cb->on_cooperative_idle) {
            delay = cb->on_cooperative_idle(cb->user);
            if (delay == 0u || delay > 15u) delay = 2u;
        }
        if (!WaitNextEvent(everyEvent, &ev, delay, NULL)) continue;
        if (ev.what == updateEvt) {
            WindowPtr uw = (WindowPtr)ev.message;
            if (uw == s_ex_ui.win) {
                SetPort(s_ex_ui.win);
                BeginUpdate(s_ex_ui.win);
                ex_paint();
                EndUpdate(s_ex_ui.win);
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
            if (hit != s_ex_ui.win) continue;
            if (part == inDrag) {
                Rect dr = qd.screenBits.bounds;
                dr.top += 20;
                DragWindow(s_ex_ui.win, ev.where, &dr);
            } else if (part == inContent) {
                Point local = ev.where;
                ControlHandle ctrl = NULL;
                SetPort(s_ex_ui.win);
                GlobalToLocal(&local);
                if (FindControl(local, s_ex_ui.win, &ctrl) && ctrl) {
                    long ref = GetControlReference(ctrl);
                    RGBColor saved_bg;
                    if (ref == 2) {
                        ControlActionUPP upp = NewControlActionUPP(ex_slider_cb);
                        theme_bg_push(&saved_bg, LabSurface());
                        (void)TrackControl(ctrl, local, upp);
                        ex_slider_cb(ctrl, 0);
                        theme_bg_pop(&saved_bg);
                        if (upp) DisposeControlActionUPP(upp);
                    } else {
                        short hit_part;
                        theme_bg_push(&saved_bg, LabSurface());
                        hit_part = TrackControl(ctrl, local, NULL);
                        theme_bg_pop(&saved_bg);
                        if (hit_part) {
                            if (ref == 1) {
                                m->fmt = clamp_int((int)GetControlValue(ctrl) - 1, 0, SP_EXPORT_COUNT - 1);
                                ex_sync_visibility();
                                ex_paint();
                            } else if (ref == 3) {
                                m->lossless = !m->lossless;
                                theme_bg_push(&saved_bg, LabSurface());
                                SetControlValue(ctrl, (short)(m->lossless ? 1 : 0));
                                theme_bg_pop(&saved_bg);
                            } else if (ref == 4) {
                                m->force_psb = !m->force_psb;
                                theme_bg_push(&saved_bg, LabSurface());
                                SetControlValue(ctrl, (short)(m->force_psb ? 1 : 0));
                                theme_bg_pop(&saved_bg);
                            } else if (ref == 10) {
                                accepted = 0; done = 1;
                            } else if (ref == 11) {
                                accepted = 1; done = 1;
                            }
                        }
                    }
                }
            }
        }
    }

    KillControls(s_ex_ui.win);
    dispose_popup_menu(SP_STUDIOS_POPUP_EXPORT_FMT, &s_ex_ui.m_fmt);
    DisposeWindow(s_ex_ui.win);
    s_ex_ui.win = NULL;
    sp_state_modal_exit(st);
    drain_updates(saved_port, cb);
    return accepted;
}

/* ========================================================================= */
/* 4. Fill (Edit > Fill...) & Stroke (Edit > Stroke...)                      */
/* ========================================================================= */

typedef struct {
    WindowPtr         win;
    SpFillStrokeModel *m;
    int               is_stroke;
    MenuHandle        m_pop;
    ControlHandle     pop_ctrl;
    ControlHandle     sld_op;
    ControlHandle     sld_w;
    ControlHandle     chk_pt;
} SpFillStrokeUi;

static SpFillStrokeUi s_fs_ui;

static void fs_paint_nums(void)
{
    unsigned long bg = LabSurface();
    unsigned long fg = LabText();
    char buf[24];
    if (s_fs_ui.is_stroke) {
        boxFill(264, 18, 52, 18, bg);
        color(fg);
        font(9, normal, fg);
        snprintf(buf, sizeof(buf), "%d px", s_fs_ui.m->stroke_width);
        label(268, 30, buf);
        boxFill(264, 92, 52, 18, bg);
        color(fg);
        font(9, normal, fg);
        snprintf(buf, sizeof(buf), "%d%%", s_fs_ui.m->stroke_opacity_pct);
        label(268, 104, buf);
    } else {
        boxFill(260, 56, 48, 18, bg);
        color(fg);
        font(9, normal, fg);
        snprintf(buf, sizeof(buf), "%d%%", s_fs_ui.m->fill_opacity_pct);
        label(264, 68, buf);
    }
}

static pascal void fs_slider_cb(ControlHandle ctrl, short part)
{
    long ref;
    (void)part;
    if (!ctrl || !s_fs_ui.m) return;
    ref = GetControlReference(ctrl);
    if (ref == 2) {
        if (s_fs_ui.is_stroke) s_fs_ui.m->stroke_opacity_pct = clamp_int((int)GetControlValue(ctrl), 1, 100);
        else s_fs_ui.m->fill_opacity_pct = clamp_int((int)GetControlValue(ctrl), 1, 100);
    } else if (ref == 3) {
        s_fs_ui.m->stroke_width = clamp_int((int)GetControlValue(ctrl), 1, 250);
    }
    SetPort(s_fs_ui.win);
    fs_paint_nums();
    apply_theme_bg_color(LabSurface());
}

static int run_fill_or_stroke_mac(SpFillStrokeModel *m, int is_stroke,
                                  SpAppState *st, const SpStudiosCallbacks *cb)
{
    const char *src_labels[SP_FILL_SOURCE_COUNT];
    static const char *const kPosLabels[3] = { "Inside", "Center", "Outside" };
    int win_w = is_stroke ? 326 : 316;
    int win_h = is_stroke ? 216 : 176;
    Rect wr, cr;
    Str255 t;
    GrafPtr saved_port;
    Boolean is_def = true;
    EventRecord ev;
    int i, done = 0, accepted = 0;

    if (!m || !st) return 0;
    memset(&s_fs_ui, 0, sizeof(s_fs_ui));
    s_fs_ui.m = m;
    s_fs_ui.is_stroke = is_stroke;
    for (i = 0; i < SP_FILL_SOURCE_COUNT; ++i) {
        src_labels[i] = sp_studios_fill_source_label(i);
    }

    center_modal_rect(win_w, win_h, &wr);
    GetPort(&saved_port);
    sp_state_modal_enter(st);
    if (CreateNewWindow(kModalClass, 0u, &wr, &s_fs_ui.win) != 0 || !s_fs_ui.win) {
        sp_state_modal_exit(st);
        SetPort(saved_port);
        return 0;
    }
    LabPString(t, is_stroke ? "Stroke" : "Fill");
    SetWTitle(s_fs_ui.win, t);
    (void)SetThemeWindowBackground(s_fs_ui.win, 1, true);
    SetPort(s_fs_ui.win);

    if (is_stroke) {
        SetRect(&cr, 80, 16, 256, 34);
        s_fs_ui.sld_w = make_slider_ctrl(s_fs_ui.win, &cr, m->stroke_width, 1, 250, 3);
        s_fs_ui.m_pop = make_popup_menu(SP_STUDIOS_POPUP_STROKE_POS, kPosLabels, 3);
        SetRect(&cr, 80, 48, 224, 70);
        s_fs_ui.pop_ctrl = make_popup_ctrl(s_fs_ui.win, &cr, SP_STUDIOS_POPUP_STROKE_POS,
                                           s_fs_ui.m_pop, 3, m->stroke_position, 1);
        SetRect(&cr, 80, 90, 256, 108);
        s_fs_ui.sld_op = make_slider_ctrl(s_fs_ui.win, &cr, m->stroke_opacity_pct, 1, 100, 2);
    } else {
        s_fs_ui.m_pop = make_popup_menu(SP_STUDIOS_POPUP_FILL_SRC, src_labels, SP_FILL_SOURCE_COUNT);
        SetRect(&cr, 80, 16, 260, 38);
        s_fs_ui.pop_ctrl = make_popup_ctrl(s_fs_ui.win, &cr, SP_STUDIOS_POPUP_FILL_SRC,
                                           s_fs_ui.m_pop, SP_FILL_SOURCE_COUNT, m->fill_source, 1);
        SetRect(&cr, 80, 54, 252, 72);
        s_fs_ui.sld_op = make_slider_ctrl(s_fs_ui.win, &cr, m->fill_opacity_pct, 1, 100, 2);
        LabPString(t, "Preserve Transparency");
        SetRect(&cr, 80, 88, 280, 106);
        s_fs_ui.chk_pt = NewControl(s_fs_ui.win, &cr, t, true,
                                    (short)(m->preserve_transparency ? 1 : 0),
                                    0, 1, kCtrlCheckBox, 4);
    }

    LabPString(t, "Cancel");
    SetRect(&cr, (short)(win_w - 154), (short)(win_h - 36), (short)(win_w - 90), (short)(win_h - 14));
    (void)NewControl(s_fs_ui.win, &cr, t, true, 0, 0, 1, kCtrlPushButton, 10);
    LabPString(t, "OK");
    SetRect(&cr, (short)(win_w - 80), (short)(win_h - 36), (short)(win_w - 16), (short)(win_h - 14));
    {
        ControlHandle ok = NewControl(s_fs_ui.win, &cr, t, true, 0, 0, 1, kCtrlPushButton, 11);
        if (ok) (void)SetControlData(ok, 0, kDefaultBtnTag, sizeof(Boolean), &is_def);
    }

    ShowWindow(s_fs_ui.win);
    SelectWindow(s_fs_ui.win);

    while (!done) {
        unsigned delay = 4u;
        if (cb && cb->on_cooperative_idle) {
            delay = cb->on_cooperative_idle(cb->user);
            if (delay == 0u || delay > 15u) delay = 2u;
        }
        if (!WaitNextEvent(everyEvent, &ev, delay, NULL)) continue;
        if (ev.what == updateEvt) {
            WindowPtr uw = (WindowPtr)ev.message;
            if (uw == s_fs_ui.win) {
                unsigned long bg = LabSurface();
                unsigned long fg = LabText();
                SetPort(s_fs_ui.win);
                BeginUpdate(s_fs_ui.win);
                boxFill(0, 0, win_w, win_h, bg);
                color(fg);
                font(9, bold, fg);
                if (is_stroke) {
                    label(14, 30, "Width:");
                    label(14, 64, "Position:");
                    label(14, 104, "Opacity:");
                    label(14, 140, "Color:");
                    paint_swatch(80, 126, 44, 22, m->stroke_rgba);
                } else {
                    label(14, 32, "Contents:");
                    label(14, 68, "Opacity:");
                }
                fs_paint_nums();
                paint_footer_divider(win_w, win_h - 46);
                draw_controls_on_theme_bg(s_fs_ui.win, bg);
                EndUpdate(s_fs_ui.win);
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
            if (hit != s_fs_ui.win) continue;
            if (part == inDrag) {
                Rect dr = qd.screenBits.bounds;
                dr.top += 20;
                DragWindow(s_fs_ui.win, ev.where, &dr);
            } else if (part == inContent) {
                Point local = ev.where;
                ControlHandle ctrl = NULL;
                SetPort(s_fs_ui.win);
                GlobalToLocal(&local);
                if (FindControl(local, s_fs_ui.win, &ctrl) && ctrl) {
                    long ref = GetControlReference(ctrl);
                    RGBColor saved_bg;
                    if (ref == 2 || ref == 3) {
                        ControlActionUPP upp = NewControlActionUPP(fs_slider_cb);
                        theme_bg_push(&saved_bg, LabSurface());
                        (void)TrackControl(ctrl, local, upp);
                        fs_slider_cb(ctrl, 0);
                        theme_bg_pop(&saved_bg);
                        if (upp) DisposeControlActionUPP(upp);
                    } else {
                        short hit_part;
                        theme_bg_push(&saved_bg, LabSurface());
                        hit_part = TrackControl(ctrl, local, NULL);
                        theme_bg_pop(&saved_bg);
                        if (hit_part) {
                            if (ref == 1) {
                                if (is_stroke) {
                                    m->stroke_position = clamp_int((int)GetControlValue(ctrl) - 1, 0, 2);
                                } else {
                                    m->fill_source = clamp_int((int)GetControlValue(ctrl) - 1, 0, SP_FILL_SOURCE_COUNT - 1);
                                }
                            } else if (ref == 4) {
                                m->preserve_transparency = !m->preserve_transparency;
                                theme_bg_push(&saved_bg, LabSurface());
                                SetControlValue(ctrl, (short)(m->preserve_transparency ? 1 : 0));
                                theme_bg_pop(&saved_bg);
                            } else if (ref == 10) {
                                accepted = 0; done = 1;
                            } else if (ref == 11) {
                                accepted = 1; done = 1;
                            }
                        }
                    }
                } else if (is_stroke && local.h >= 80 && local.h <= 124 && local.v >= 126 && local.v <= 148) {
                    if (cb && cb->pick_color) {
                        cb->pick_color(cb->user, "Stroke Color", m->stroke_rgba);
                        SetPort(s_fs_ui.win);
                        paint_swatch(80, 126, 44, 22, m->stroke_rgba);
                    }
                }
            }
        }
    }

    KillControls(s_fs_ui.win);
    dispose_popup_menu((short)(is_stroke ? SP_STUDIOS_POPUP_STROKE_POS : SP_STUDIOS_POPUP_FILL_SRC),
                       &s_fs_ui.m_pop);
    DisposeWindow(s_fs_ui.win);
    s_fs_ui.win = NULL;
    sp_state_modal_exit(st);
    drain_updates(saved_port, cb);
    return accepted;
}

int sp_studios_ui_fill_mac(SpFillStrokeModel *m, SpAppState *st,
                           const SpStudiosCallbacks *cb)
{
    return run_fill_or_stroke_mac(m, 0, st, cb);
}

int sp_studios_ui_stroke_mac(SpFillStrokeModel *m, SpAppState *st,
                             const SpStudiosCallbacks *cb)
{
    return run_fill_or_stroke_mac(m, 1, st, cb);
}

/* ========================================================================= */
/* 5. Layer Styles / Blending Options (SHUI_DLG_SIDEBAR, <= 380 px tall)     */
/* ========================================================================= */

typedef struct {
    WindowPtr           win;
    ShuiDialogState     dst;
    SpLayerEffectsModel *m;
    uint64_t            layer_id;
    MenuHandle          m_spos;
    MenuHandle          m_gsrc;
    MenuHandle          m_bstyle;
    MenuHandle          m_btech;
    MenuHandle          m_grstyle;
    ControlHandle       chk_prev;
    ControlHandle       btn_reset;
    ControlHandle       btn_cancel;
    ControlHandle       btn_ok;
    /* Dynamic body controls (rebuilt on active_section change). */
    ControlHandle       body_ctrls[8];
    int                 body_refs[8];
    int                 body_count;
    int                 preview_dirty;
    uint32_t            dirty_ticks;
    int                 preview_undo_count;
} SpFxUi;

static SpFxUi s_fx_ui;
static char   s_fx_json[8192];

static int fx_bx(void) { return (int)s_fx_ui.dst.rects.body.x; }
static int fx_by(void) { return (int)s_fx_ui.dst.rects.body.y; }

static void fx_dispose_body_ctrls(void)
{
    int i;
    for (i = 0; i < s_fx_ui.body_count; ++i) {
        if (s_fx_ui.body_ctrls[i]) {
            DisposeControl(s_fx_ui.body_ctrls[i]);
            s_fx_ui.body_ctrls[i] = NULL;
        }
        s_fx_ui.body_refs[i] = 0;
    }
    s_fx_ui.body_count = 0;
}

static void fx_add_slider(int y_off, int val, int vmin, int vmax, int ref)
{
    Rect r;
    int idx = s_fx_ui.body_count;
    if (idx >= 8) return;
    SetRect(&r, (short)(fx_bx() + 92), (short)(fx_by() + y_off),
            (short)(fx_bx() + 262), (short)(fx_by() + y_off + 18));
    s_fx_ui.body_ctrls[idx] = make_slider_ctrl(s_fx_ui.win, &r, val, vmin, vmax, (long)ref);
    /* Restore active theme background pattern after make_slider_ctrl's pop. */
    apply_theme_bg_color(LabSurface());
    s_fx_ui.body_refs[idx] = ref;
    s_fx_ui.body_count++;
}

static void fx_add_chk(int y_off, const char *lbl, int val, int ref)
{
    Rect r;
    Str255 t;
    int idx = s_fx_ui.body_count;
    if (idx >= 8) return;
    LabPString(t, lbl);
    SetRect(&r, (short)(fx_bx() + 92), (short)(fx_by() + y_off),
            (short)(fx_bx() + 290), (short)(fx_by() + y_off + 18));
    s_fx_ui.body_ctrls[idx] = NewControl(s_fx_ui.win, &r, t, true,
                                         (short)(val ? 1 : 0), 0, 1,
                                         kCtrlCheckBox, (long)ref);
    s_fx_ui.body_refs[idx] = ref;
    s_fx_ui.body_count++;
}

static void fx_add_popup(int y_off, short menu_id, MenuHandle mh,
                         int item_count, int val_0based, int ref)
{
    Rect r;
    int idx = s_fx_ui.body_count;
    if (idx >= 8) return;
    SetRect(&r, (short)(fx_bx() + 92), (short)(fx_by() + y_off),
            (short)(fx_bx() + 262), (short)(fx_by() + y_off + 22));
    s_fx_ui.body_ctrls[idx] = make_popup_ctrl(s_fx_ui.win, &r, menu_id, mh,
                                              item_count, val_0based, (long)ref);
    /* Restore active theme background pattern after make_popup_ctrl's pop. */
    apply_theme_bg_color(LabSurface());
    s_fx_ui.body_refs[idx] = ref;
    s_fx_ui.body_count++;
}

/* Body control ref IDs:
   101=opacity, 102=distance, 103=angle, 104=size, 105=spread/choke,
   106=range, 107=depth, 108=soften, 109=grad_scale/pattern_scale,
   120=knocks_out/anti_alias/bevel_up/invert/grad_rev/pattern_link,
   130=stroke_pos popup, 131=glow_src popup, 132=bevel_style popup,
   133=bevel_tech popup, 134=grad_style popup */

static void fx_rebuild_body_ctrls(void)
{
    int sec = clamp_int(s_fx_ui.dst.active_section, 0, SP_FX_COUNT - 1);
    const SpEffectParams *fx = &s_fx_ui.m->effects[sec];
    RGBColor saved_bg;
    SetPort(s_fx_ui.win);
    theme_bg_push(&saved_bg, LabSurface());
    fx_dispose_body_ctrls();
    switch (sec) {
    case SP_FX_DROP_SHADOW:
    case SP_FX_INNER_SHADOW:
        fx_add_slider(36, fx->opacity_pct, 0, 100, 101);
        fx_add_slider(66, fx->distance, 0, 250, 102);
        fx_add_slider(96, fx->angle, -180, 180, 103);
        fx_add_slider(126, fx->size, 0, 250, 104);
        fx_add_slider(156, fx->spread_pct, 0, 100, 105);
        fx_add_chk(216, (sec == SP_FX_DROP_SHADOW) ? "Layer Knocks Out Shadow" : "Anti-aliased",
                   (sec == SP_FX_DROP_SHADOW) ? fx->knocks_out : fx->anti_alias, 120);
        break;
    case SP_FX_OUTER_GLOW:
    case SP_FX_INNER_GLOW:
        fx_add_slider(36, fx->opacity_pct, 0, 100, 101);
        fx_add_slider(66, fx->size, 0, 250, 104);
        fx_add_slider(96, fx->range_pct, 1, 100, 106);
        fx_add_slider(126, fx->spread_pct, 0, 100, 105);
        if (sec == SP_FX_INNER_GLOW) {
            fx_add_popup(188, SP_STUDIOS_POPUP_FX_GLOW_SRC, s_fx_ui.m_gsrc, 2,
                         fx->glow_source, 131);
        }
        break;
    case SP_FX_BEVEL_EMBOSS:
        fx_add_popup(34, SP_STUDIOS_POPUP_FX_BEVEL_STYLE, s_fx_ui.m_bstyle, 5,
                     fx->bevel_style, 132);
        fx_add_popup(64, SP_STUDIOS_POPUP_FX_BEVEL_TECH, s_fx_ui.m_btech, 3,
                     fx->bevel_technique, 133);
        fx_add_slider(98, fx->depth_pct, 0, 1000, 107);
        fx_add_slider(128, fx->size, 0, 250, 104);
        fx_add_slider(158, fx->soften, 0, 16, 108);
        fx_add_chk(190, "Direction Up", fx->bevel_up, 120);
        break;
    case SP_FX_SATIN:
        fx_add_slider(36, fx->opacity_pct, 0, 100, 101);
        fx_add_slider(66, fx->angle, -180, 180, 103);
        fx_add_slider(96, fx->distance, 0, 250, 102);
        fx_add_slider(126, fx->size, 0, 250, 104);
        fx_add_chk(190, "Invert", fx->invert, 120);
        break;
    case SP_FX_COLOR_OVERLAY:
        fx_add_slider(36, fx->opacity_pct, 0, 100, 101);
        break;
    case SP_FX_GRADIENT_OVERLAY:
        fx_add_slider(36, fx->opacity_pct, 0, 100, 101);
        fx_add_popup(64, SP_STUDIOS_POPUP_FX_GRAD_STYLE, s_fx_ui.m_grstyle, 5,
                     fx->grad_style, 134);
        fx_add_slider(98, fx->angle, -180, 180, 103);
        fx_add_slider(128, fx->grad_scale_pct, 10, 1000, 109);
        fx_add_chk(162, "Reverse", fx->grad_reverse, 120);
        break;
    case SP_FX_PATTERN_OVERLAY:
        fx_add_slider(36, fx->opacity_pct, 0, 100, 101);
        fx_add_slider(66, fx->pattern_scale_pct, 1, 1000, 109);
        fx_add_slider(96, fx->angle, -180, 180, 103);
        fx_add_chk(132, "Link with Layer", fx->pattern_link, 120);
        break;
    case SP_FX_STROKE:
    default:
        fx_add_slider(36, fx->size, 1, 250, 104);
        fx_add_popup(66, SP_STUDIOS_POPUP_FX_STROKE_POS, s_fx_ui.m_spos, 3,
                     fx->stroke_position, 130);
        fx_add_slider(100, fx->opacity_pct, 0, 100, 101);
        break;
    }
    theme_bg_pop(&saved_bg);
}

static void fx_paint_row_val(int y_off, const char *txt)
{
    unsigned long bg = LabSurface();
    unsigned long fg = LabText();
    boxFill(fx_bx() + 266, fx_by() + y_off - 2, 56, 18, bg);
    color(fg);
    font(9, normal, fg);
    clipped(fx_bx() + 268, fx_by() + y_off + 11, 52, (char *)txt);
}

static void fx_paint_body(void)
{
    int bx = fx_bx(), by = fx_by();
    int bw = (int)s_fx_ui.dst.rects.body.w;
    int bh = (int)s_fx_ui.dst.rects.body.h;
    int sec = clamp_int(s_fx_ui.dst.active_section, 0, SP_FX_COUNT - 1);
    const SpEffectParams *fx = &s_fx_ui.m->effects[sec];
    unsigned long bg = LabSurface();
    unsigned long fg = LabText();
    char buf[32];

    boxFill(bx, by, bw, bh, bg);
    color(fg);
    font(10, bold, fg);
    clipped(bx + 6, by + 16, bw - 12, (char *)sp_studios_effect_label(sec));
    boxFill(bx + 4, by + 22, bw - 8, 1, shade);
    font(9, bold, fg);

    switch (sec) {
    case SP_FX_DROP_SHADOW:
    case SP_FX_INNER_SHADOW:
        label(bx + 6, by + 48, "Opacity:");
        snprintf(buf, sizeof(buf), "%d%%", fx->opacity_pct); fx_paint_row_val(37, buf);
        label(bx + 6, by + 78, "Distance:");
        snprintf(buf, sizeof(buf), "%d px", fx->distance); fx_paint_row_val(67, buf);
        label(bx + 6, by + 108, "Angle:");
        snprintf(buf, sizeof(buf), "%d deg", fx->angle); fx_paint_row_val(97, buf);
        label(bx + 6, by + 138, "Size:");
        snprintf(buf, sizeof(buf), "%d px", fx->size); fx_paint_row_val(127, buf);
        label(bx + 6, by + 168, (sec == SP_FX_DROP_SHADOW) ? "Spread:" : "Choke:");
        snprintf(buf, sizeof(buf), "%d%%", fx->spread_pct); fx_paint_row_val(157, buf);
        label(bx + 6, by + 198, "Color:");
        paint_swatch(bx + 92, by + 184, 44, 20, fx->color);
        break;
    case SP_FX_OUTER_GLOW:
    case SP_FX_INNER_GLOW:
        label(bx + 6, by + 48, "Opacity:");
        snprintf(buf, sizeof(buf), "%d%%", fx->opacity_pct); fx_paint_row_val(37, buf);
        label(bx + 6, by + 78, "Size:");
        snprintf(buf, sizeof(buf), "%d px", fx->size); fx_paint_row_val(67, buf);
        label(bx + 6, by + 108, "Range:");
        snprintf(buf, sizeof(buf), "%d%%", fx->range_pct); fx_paint_row_val(97, buf);
        label(bx + 6, by + 138, (sec == SP_FX_OUTER_GLOW) ? "Spread:" : "Choke:");
        snprintf(buf, sizeof(buf), "%d%%", fx->spread_pct); fx_paint_row_val(127, buf);
        label(bx + 6, by + 168, "Color:");
        paint_swatch(bx + 92, by + 154, 44, 20, fx->color);
        if (sec == SP_FX_INNER_GLOW) {
            label(bx + 6, by + 202, "Source:");
        }
        break;
    case SP_FX_BEVEL_EMBOSS:
        label(bx + 6, by + 48, "Style:");
        label(bx + 6, by + 78, "Technique:");
        label(bx + 6, by + 110, "Depth:");
        snprintf(buf, sizeof(buf), "%d%%", fx->depth_pct); fx_paint_row_val(99, buf);
        label(bx + 6, by + 140, "Size:");
        snprintf(buf, sizeof(buf), "%d px", fx->size); fx_paint_row_val(129, buf);
        label(bx + 6, by + 170, "Soften:");
        snprintf(buf, sizeof(buf), "%d px", fx->soften); fx_paint_row_val(159, buf);
        break;
    case SP_FX_SATIN:
        label(bx + 6, by + 48, "Opacity:");
        snprintf(buf, sizeof(buf), "%d%%", fx->opacity_pct); fx_paint_row_val(37, buf);
        label(bx + 6, by + 78, "Angle:");
        snprintf(buf, sizeof(buf), "%d deg", fx->angle); fx_paint_row_val(67, buf);
        label(bx + 6, by + 108, "Distance:");
        snprintf(buf, sizeof(buf), "%d px", fx->distance); fx_paint_row_val(97, buf);
        label(bx + 6, by + 138, "Size:");
        snprintf(buf, sizeof(buf), "%d px", fx->size); fx_paint_row_val(127, buf);
        label(bx + 6, by + 168, "Color:");
        paint_swatch(bx + 92, by + 154, 44, 20, fx->color);
        break;
    case SP_FX_COLOR_OVERLAY:
        label(bx + 6, by + 48, "Opacity:");
        snprintf(buf, sizeof(buf), "%d%%", fx->opacity_pct); fx_paint_row_val(37, buf);
        label(bx + 6, by + 84, "Color:");
        paint_swatch(bx + 92, by + 70, 56, 22, fx->color);
        break;
    case SP_FX_GRADIENT_OVERLAY:
        label(bx + 6, by + 48, "Opacity:");
        snprintf(buf, sizeof(buf), "%d%%", fx->opacity_pct); fx_paint_row_val(37, buf);
        label(bx + 6, by + 78, "Style:");
        label(bx + 6, by + 110, "Angle:");
        snprintf(buf, sizeof(buf), "%d deg", fx->angle); fx_paint_row_val(99, buf);
        label(bx + 6, by + 140, "Scale:");
        snprintf(buf, sizeof(buf), "%d%%", fx->grad_scale_pct); fx_paint_row_val(129, buf);
        label(bx + 6, by + 202, "Stops:");
        paint_swatch(bx + 92, by + 188, 36, 20, fx->stops[0].color);
        paint_swatch(bx + 136, by + 188, 36, 20, fx->stops[1].color);
        break;
    case SP_FX_PATTERN_OVERLAY:
        label(bx + 6, by + 48, "Opacity:");
        snprintf(buf, sizeof(buf), "%d%%", fx->opacity_pct); fx_paint_row_val(37, buf);
        label(bx + 6, by + 78, "Scale:");
        snprintf(buf, sizeof(buf), "%d%%", fx->pattern_scale_pct); fx_paint_row_val(67, buf);
        label(bx + 6, by + 108, "Angle:");
        snprintf(buf, sizeof(buf), "%d deg", fx->angle); fx_paint_row_val(97, buf);
        break;
    case SP_FX_STROKE:
    default:
        label(bx + 6, by + 48, "Size:");
        snprintf(buf, sizeof(buf), "%d px", fx->size); fx_paint_row_val(37, buf);
        label(bx + 6, by + 80, "Position:");
        label(bx + 6, by + 112, "Opacity:");
        snprintf(buf, sizeof(buf), "%d%%", fx->opacity_pct); fx_paint_row_val(101, buf);
        label(bx + 6, by + 146, "Color:");
        paint_swatch(bx + 92, by + 132, 44, 20, fx->color);
        break;
    }
    draw_controls_on_theme_bg(s_fx_ui.win, LabSurface());
}

static void fx_mark_dirty(void)
{
    s_fx_ui.preview_dirty = 1;
    s_fx_ui.dirty_ticks = (uint32_t)TickCount();
}

static void fx_undo_previews(const SpStudiosCallbacks *cb)
{
    while (s_fx_ui.preview_undo_count > 0 && cb && cb->on_undo) {
        if (!cb->on_undo(cb->user)) break;
        s_fx_ui.preview_undo_count--;
    }
}

static void fx_send_preview(const SpStudiosCallbacks *cb)
{
    int n;
    if (!cb || !cb->on_exec || !s_fx_ui.dst.preview_enabled) return;
    n = sp_studios_fmt_set_effects(s_fx_ui.m, s_fx_ui.layer_id, s_fx_json, sizeof(s_fx_json));
    if (n > 0 && cb->on_exec(cb->user, s_fx_json, (uint32_t)n, NULL)) {
        if (!cb->on_wait_idle || cb->on_wait_idle(cb->user, 300u)) {
            s_fx_ui.preview_undo_count++;
        }
    }
}

static pascal void fx_slider_cb(ControlHandle ctrl, short part)
{
    int sec = clamp_int(s_fx_ui.dst.active_section, 0, SP_FX_COUNT - 1);
    SpEffectParams *fx = &s_fx_ui.m->effects[sec];
    long ref;
    int v;
    char buf[24];
    (void)part;
    if (!ctrl) return;
    ref = GetControlReference(ctrl);
    v = (int)GetControlValue(ctrl);
    SetPort(s_fx_ui.win);
    switch (ref) {
    case 101:
        fx->opacity_pct = clamp_int(v, 0, 100);
        snprintf(buf, sizeof(buf), "%d%%", fx->opacity_pct);
        fx_paint_row_val((sec == SP_FX_STROKE) ? 101 : 37, buf);
        break;
    case 102:
        fx->distance = clamp_int(v, 0, 250);
        snprintf(buf, sizeof(buf), "%d px", fx->distance);
        fx_paint_row_val((sec == SP_FX_SATIN) ? 97 : 67, buf);
        break;
    case 103:
        fx->angle = clamp_int(v, -180, 180);
        snprintf(buf, sizeof(buf), "%d deg", fx->angle);
        fx_paint_row_val((sec == SP_FX_SATIN) ? 67 : ((sec == SP_FX_GRADIENT_OVERLAY) ? 99 : 97), buf);
        break;
    case 104:
        fx->size = clamp_int(v, (sec == SP_FX_STROKE) ? 1 : 0, 250);
        snprintf(buf, sizeof(buf), "%d px", fx->size);
        if (sec == SP_FX_STROKE) fx_paint_row_val(37, buf);
        else if (sec == SP_FX_OUTER_GLOW || sec == SP_FX_INNER_GLOW) fx_paint_row_val(67, buf);
        else fx_paint_row_val(127, buf);
        break;
    case 105:
        fx->spread_pct = clamp_int(v, 0, 100);
        snprintf(buf, sizeof(buf), "%d%%", fx->spread_pct);
        fx_paint_row_val((sec == SP_FX_OUTER_GLOW || sec == SP_FX_INNER_GLOW) ? 127 : 157, buf);
        break;
    case 106:
        fx->range_pct = clamp_int(v, 1, 100);
        snprintf(buf, sizeof(buf), "%d%%", fx->range_pct);
        fx_paint_row_val(97, buf);
        break;
    case 107:
        fx->depth_pct = clamp_int(v, 0, 1000);
        snprintf(buf, sizeof(buf), "%d%%", fx->depth_pct);
        fx_paint_row_val(99, buf);
        break;
    case 108:
        fx->soften = clamp_int(v, 0, 16);
        snprintf(buf, sizeof(buf), "%d px", fx->soften);
        fx_paint_row_val(159, buf);
        break;
    case 109:
        if (sec == SP_FX_GRADIENT_OVERLAY) {
            fx->grad_scale_pct = clamp_int(v, 10, 1000);
            snprintf(buf, sizeof(buf), "%d%%", fx->grad_scale_pct);
            fx_paint_row_val(129, buf);
        } else {
            fx->pattern_scale_pct = clamp_int(v, 1, 1000);
            snprintf(buf, sizeof(buf), "%d%%", fx->pattern_scale_pct);
            fx_paint_row_val(67, buf);
        }
        break;
    default:
        break;
    }
    fx->enabled = 1;
    s_fx_ui.dst.sections[sec].enabled = 1u;
    shui_dialog_draw_sections_mac(&s_fx_ui.dst);
    apply_theme_bg_color(LabSurface());
    fx_mark_dirty();
}

int sp_studios_ui_layer_styles_mac(SpLayerEffectsModel *m, uint64_t layer_id,
                                   SpAppState *st, const SpStudiosCallbacks *cb)
{
    static const char *const kPosLbl[3] = { "Inside", "Center", "Outside" };
    static const char *const kGlowSrc[2] = { "Edge", "Center" };
    static const char *const kBStyle[5] = {
        "Inner Bevel", "Outer Bevel", "Emboss", "Pillow Emboss", "Stroke Emboss"
    };
    static const char *const kBTech[3] = { "Smooth", "Chisel Hard", "Chisel Soft" };
    static const char *const kGStyle[5] = {
        "Linear", "Radial", "Angle", "Reflected", "Diamond"
    };
    ShuiDialogLayoutOpts opts;
    Rect wr, cr;
    Str255 t;
    GrafPtr saved_port;
    Boolean is_def = true;
    EventRecord ev;
    int i, done = 0, accepted = 0;

    if (!m || !st) return 0;
    memset(&s_fx_ui, 0, sizeof(s_fx_ui));
    s_fx_ui.m = m;
    s_fx_ui.layer_id = layer_id;

    memset(&opts, 0, sizeof(opts));
    /* Real document canvas is the live preview; keep full 340 px body width. */
    opts.has_preview = 0;
    opts.has_reset = 1;
    opts.show_sidebar_checkboxes = 1;
    opts.screen_w = qd.screenBits.bounds.right;
    opts.screen_h = qd.screenBits.bounds.bottom;
    opts.req_w = 520;
    opts.req_h = 340;
    opts.sidebar_w = 148;
    shui_dialog_state_init(&s_fx_ui.dst, SHUI_DLG_SIDEBAR, &opts);
    s_fx_ui.dst.preview_enabled = 1;
    s_fx_ui.dst.row_height = 24;
    for (i = 0; i < SP_FX_COUNT; ++i) {
        (void)shui_dialog_add_section(&s_fx_ui.dst, sp_studios_effect_label(i), 1,
                                      m->effects[i].enabled);
    }

    SetRect(&wr,
            s_fx_ui.dst.rects.window.x,
            s_fx_ui.dst.rects.window.y,
            (short)(s_fx_ui.dst.rects.window.x + s_fx_ui.dst.rects.window.w),
            (short)(s_fx_ui.dst.rects.window.y + s_fx_ui.dst.rects.window.h));
    if (wr.top < 42) OffsetRect(&wr, 0, (short)(42 - wr.top));

    GetPort(&saved_port);
    sp_state_modal_enter(st);
    if (CreateNewWindow(kModalClass, 0u, &wr, &s_fx_ui.win) != 0 || !s_fx_ui.win) {
        sp_state_modal_exit(st);
        SetPort(saved_port);
        return 0;
    }
    LabPString(t, "Layer Styles");
    SetWTitle(s_fx_ui.win, t);
    (void)SetThemeWindowBackground(s_fx_ui.win, 1, true);
    SetPort(s_fx_ui.win);

    s_fx_ui.m_spos    = make_popup_menu(SP_STUDIOS_POPUP_FX_STROKE_POS, kPosLbl, 3);
    s_fx_ui.m_gsrc    = make_popup_menu(SP_STUDIOS_POPUP_FX_GLOW_SRC, kGlowSrc, 2);
    s_fx_ui.m_bstyle  = make_popup_menu(SP_STUDIOS_POPUP_FX_BEVEL_STYLE, kBStyle, 5);
    s_fx_ui.m_btech   = make_popup_menu(SP_STUDIOS_POPUP_FX_BEVEL_TECH, kBTech, 3);
    s_fx_ui.m_grstyle = make_popup_menu(SP_STUDIOS_POPUP_FX_GRAD_STYLE, kGStyle, 5);

    LabPString(t, "Preview");
    SetRect(&cr, 12,
            (short)(s_fx_ui.dst.rects.footer.y + 9),
            90,
            (short)(s_fx_ui.dst.rects.footer.y + 29));
    s_fx_ui.chk_prev = NewControl(s_fx_ui.win, &cr, t, true, 1, 0, 1, kCtrlCheckBox, 1);

    LabPString(t, "Reset");
    SetRect(&cr, s_fx_ui.dst.rects.reset_btn.x, s_fx_ui.dst.rects.reset_btn.y,
            (short)(s_fx_ui.dst.rects.reset_btn.x + s_fx_ui.dst.rects.reset_btn.w),
            (short)(s_fx_ui.dst.rects.reset_btn.y + s_fx_ui.dst.rects.reset_btn.h));
    s_fx_ui.btn_reset = NewControl(s_fx_ui.win, &cr, t, true, 0, 0, 1, kCtrlPushButton, 2);

    LabPString(t, "Cancel");
    SetRect(&cr, s_fx_ui.dst.rects.cancel_btn.x, s_fx_ui.dst.rects.cancel_btn.y,
            (short)(s_fx_ui.dst.rects.cancel_btn.x + s_fx_ui.dst.rects.cancel_btn.w),
            (short)(s_fx_ui.dst.rects.cancel_btn.y + s_fx_ui.dst.rects.cancel_btn.h));
    s_fx_ui.btn_cancel = NewControl(s_fx_ui.win, &cr, t, true, 0, 0, 1, kCtrlPushButton, 10);

    LabPString(t, "OK");
    SetRect(&cr, s_fx_ui.dst.rects.ok_btn.x, s_fx_ui.dst.rects.ok_btn.y,
            (short)(s_fx_ui.dst.rects.ok_btn.x + s_fx_ui.dst.rects.ok_btn.w),
            (short)(s_fx_ui.dst.rects.ok_btn.y + s_fx_ui.dst.rects.ok_btn.h));
    s_fx_ui.btn_ok = NewControl(s_fx_ui.win, &cr, t, true, 0, 0, 1, kCtrlPushButton, 11);
    if (s_fx_ui.btn_ok) {
        (void)SetControlData(s_fx_ui.btn_ok, 0, kDefaultBtnTag, sizeof(Boolean), &is_def);
    }

    fx_rebuild_body_ctrls();
    ShowWindow(s_fx_ui.win);
    SelectWindow(s_fx_ui.win);

    while (!done) {
        unsigned delay = 4u;
        if (s_fx_ui.preview_dirty &&
            (uint32_t)((uint32_t)TickCount() - s_fx_ui.dirty_ticks) >= kFxPreviewDelay) {
            s_fx_ui.preview_dirty = 0;
            fx_send_preview(cb);
        }
        if (cb && cb->on_cooperative_idle) {
            delay = cb->on_cooperative_idle(cb->user);
            if (delay == 0u || delay > 15u) delay = 2u;
        }
        if (!WaitNextEvent(everyEvent, &ev, delay, NULL)) continue;
        if (ev.what == updateEvt) {
            WindowPtr uw = (WindowPtr)ev.message;
            if (uw == s_fx_ui.win) {
                SetPort(s_fx_ui.win);
                BeginUpdate(s_fx_ui.win);
                boxFill(0, 0, s_fx_ui.dst.rects.window.w, s_fx_ui.dst.rects.window.h, LabSurface());
                shui_dialog_draw_sections_mac(&s_fx_ui.dst);
                paint_footer_divider(s_fx_ui.dst.rects.window.w, s_fx_ui.dst.rects.footer.y - 2);
                fx_paint_body();
                EndUpdate(s_fx_ui.win);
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
            if (hit != s_fx_ui.win) continue;
            if (part == inDrag) {
                Rect dr = qd.screenBits.bounds;
                dr.top += 20;
                DragWindow(s_fx_ui.win, ev.where, &dr);
            } else if (part == inContent) {
                Point local = ev.where;
                ControlHandle ctrl = NULL;
                int is_chk = 0;
                int sidx;
                SetPort(s_fx_ui.win);
                GlobalToLocal(&local);
                sidx = shui_dialog_sidebar_hit(&s_fx_ui.dst, local.h, local.v, &is_chk);
                if (sidx >= 0 && sidx < SP_FX_COUNT) {
                    if (is_chk) {
                        int en = shui_dialog_toggle_section_enabled(&s_fx_ui.dst, sidx);
                        m->effects[sidx].enabled = en ? 1 : 0;
                        fx_mark_dirty();
                    }
                    (void)shui_dialog_set_active_section(&s_fx_ui.dst, sidx);
                    shui_dialog_draw_sections_mac(&s_fx_ui.dst);
                    fx_rebuild_body_ctrls();
                    fx_paint_body();
                } else if (FindControl(local, s_fx_ui.win, &ctrl) && ctrl) {
                    long ref = GetControlReference(ctrl);
                    RGBColor saved_bg;
                    if (ref >= 101 && ref <= 109) {
                        ControlActionUPP upp = NewControlActionUPP(fx_slider_cb);
                        theme_bg_push(&saved_bg, LabSurface());
                        (void)TrackControl(ctrl, local, upp);
                        fx_slider_cb(ctrl, 0);
                        theme_bg_pop(&saved_bg);
                        if (upp) DisposeControlActionUPP(upp);
                    } else {
                        short hit_part;
                        theme_bg_push(&saved_bg, LabSurface());
                        hit_part = TrackControl(ctrl, local, NULL);
                        theme_bg_pop(&saved_bg);
                        if (hit_part) {
                            int sec = clamp_int(s_fx_ui.dst.active_section, 0, SP_FX_COUNT - 1);
                            SpEffectParams *fx = &m->effects[sec];
                            if (ref == 1) {
                                s_fx_ui.dst.preview_enabled = !s_fx_ui.dst.preview_enabled;
                                theme_bg_push(&saved_bg, LabSurface());
                                SetControlValue(ctrl, (short)(s_fx_ui.dst.preview_enabled ? 1 : 0));
                                theme_bg_pop(&saved_bg);
                                if (s_fx_ui.dst.preview_enabled) fx_send_preview(cb);
                                else fx_undo_previews(cb);
                            } else if (ref == 2) {
                                sp_studios_effects_init(m);
                                for (i = 0; i < SP_FX_COUNT; ++i) s_fx_ui.dst.sections[i].enabled = 0u;
                                shui_dialog_draw_sections_mac(&s_fx_ui.dst);
                                fx_rebuild_body_ctrls();
                                fx_paint_body();
                                fx_mark_dirty();
                            } else if (ref == 10) {
                                accepted = 0; done = 1;
                            } else if (ref == 11) {
                                accepted = 1; done = 1;
                            } else if (ref == 120) {
                                if (sec == SP_FX_DROP_SHADOW) fx->knocks_out = !fx->knocks_out;
                                else if (sec == SP_FX_INNER_SHADOW) fx->anti_alias = !fx->anti_alias;
                                else if (sec == SP_FX_BEVEL_EMBOSS) fx->bevel_up = !fx->bevel_up;
                                else if (sec == SP_FX_SATIN) fx->invert = !fx->invert;
                                else if (sec == SP_FX_GRADIENT_OVERLAY) fx->grad_reverse = !fx->grad_reverse;
                                else if (sec == SP_FX_PATTERN_OVERLAY) fx->pattern_link = !fx->pattern_link;
                                theme_bg_push(&saved_bg, LabSurface());
                                SetControlValue(ctrl, (short)(GetControlValue(ctrl) ? 0 : 1));
                                theme_bg_pop(&saved_bg);
                                fx->enabled = 1;
                                s_fx_ui.dst.sections[sec].enabled = 1u;
                                shui_dialog_draw_sections_mac(&s_fx_ui.dst);
                                fx_mark_dirty();
                            } else if (ref == 130) {
                                fx->stroke_position = clamp_int((int)GetControlValue(ctrl) - 1, 0, 2);
                                fx->enabled = 1; s_fx_ui.dst.sections[sec].enabled = 1u; fx_mark_dirty();
                            } else if (ref == 131) {
                                fx->glow_source = clamp_int((int)GetControlValue(ctrl) - 1, 0, 1);
                                fx->enabled = 1; s_fx_ui.dst.sections[sec].enabled = 1u; fx_mark_dirty();
                            } else if (ref == 132) {
                                fx->bevel_style = clamp_int((int)GetControlValue(ctrl) - 1, 0, 4);
                                fx->enabled = 1; s_fx_ui.dst.sections[sec].enabled = 1u; fx_mark_dirty();
                            } else if (ref == 133) {
                                fx->bevel_technique = clamp_int((int)GetControlValue(ctrl) - 1, 0, 2);
                                fx->enabled = 1; s_fx_ui.dst.sections[sec].enabled = 1u; fx_mark_dirty();
                            } else if (ref == 134) {
                                fx->grad_style = clamp_int((int)GetControlValue(ctrl) - 1, 0, 4);
                                fx->enabled = 1; s_fx_ui.dst.sections[sec].enabled = 1u; fx_mark_dirty();
                            }
                        }
                    }
                } else if (cb && cb->pick_color) {
                    int sec = clamp_int(s_fx_ui.dst.active_section, 0, SP_FX_COUNT - 1);
                    SpEffectParams *fx = &m->effects[sec];
                    int bx = fx_bx(), by = fx_by();
                    int sw_y = -1;
                    uint8_t *target_rgba = NULL;
                    if (sec == SP_FX_DROP_SHADOW || sec == SP_FX_INNER_SHADOW) { sw_y = by + 184; target_rgba = fx->color; }
                    else if (sec == SP_FX_OUTER_GLOW || sec == SP_FX_INNER_GLOW || sec == SP_FX_SATIN) { sw_y = by + 154; target_rgba = fx->color; }
                    else if (sec == SP_FX_COLOR_OVERLAY) { sw_y = by + 70; target_rgba = fx->color; }
                    else if (sec == SP_FX_STROKE) { sw_y = by + 132; target_rgba = fx->color; }
                    else if (sec == SP_FX_GRADIENT_OVERLAY && local.v >= by + 188 && local.v <= by + 208) {
                        if (local.h >= bx + 92 && local.h <= bx + 128) target_rgba = fx->stops[0].color;
                        else if (local.h >= bx + 136 && local.h <= bx + 172) target_rgba = fx->stops[1].color;
                        if (target_rgba) {
                            cb->pick_color(cb->user, "Gradient Stop Color", target_rgba);
                            fx->enabled = 1;
                            s_fx_ui.dst.sections[sec].enabled = 1u;
                            SetPort(s_fx_ui.win);
                            shui_dialog_draw_sections_mac(&s_fx_ui.dst);
                            fx_paint_body();
                            fx_mark_dirty();
                        }
                    }
                    if (target_rgba && sw_y >= 0 && local.h >= bx + 92 && local.h <= bx + 148 &&
                        local.v >= sw_y && local.v <= sw_y + 22) {
                        cb->pick_color(cb->user, "Effect Color", target_rgba);
                        fx->enabled = 1;
                        s_fx_ui.dst.sections[sec].enabled = 1u;
                        SetPort(s_fx_ui.win);
                        shui_dialog_draw_sections_mac(&s_fx_ui.dst);
                        fx_paint_body();
                        fx_mark_dirty();
                    }
                }
            }
        }
    }

    /* Undo preview steps on both Cancel (restoring exact prior effects and history)
       and OK (so the caller commits one clean layer.setEffects undo entry). */
    fx_undo_previews(cb);
    (void)layer_id;

    fx_dispose_body_ctrls();
    KillControls(s_fx_ui.win);
    dispose_popup_menu(SP_STUDIOS_POPUP_FX_STROKE_POS, &s_fx_ui.m_spos);
    dispose_popup_menu(SP_STUDIOS_POPUP_FX_GLOW_SRC, &s_fx_ui.m_gsrc);
    dispose_popup_menu(SP_STUDIOS_POPUP_FX_BEVEL_STYLE, &s_fx_ui.m_bstyle);
    dispose_popup_menu(SP_STUDIOS_POPUP_FX_BEVEL_TECH, &s_fx_ui.m_btech);
    dispose_popup_menu(SP_STUDIOS_POPUP_FX_GRAD_STYLE, &s_fx_ui.m_grstyle);
    DisposeWindow(s_fx_ui.win);
    s_fx_ui.win = NULL;
    sp_state_modal_exit(st);
    drain_updates(saved_port, cb);
    return accepted;
}

/* ========================================================================= */
/* 6. Liquify Studio (SHUI_DLG_STUDIO, <= 380 px tall)                       */
/* ========================================================================= */

#define SP_LIQ_MAX_PTS 32

typedef struct {
    WindowPtr       win;
    ShuiDialogState dst;
    SpLiquifyModel  *m;
    uint64_t        layer_id;
    ShuiLiveCanvas  lc;
    GWorldPtr       preview_gw;
    int             preview_w;
    int             preview_h;
    int             owns_gw;
    ControlHandle   sld_size;
    ControlHandle   sld_dens;
    ControlHandle   sld_pres;
    ControlHandle   sld_rate;
    ControlHandle   btn_reset;
    ControlHandle   btn_cancel;
    ControlHandle   btn_ok;
} SpLiqUi;

static SpLiqUi s_liq_ui;
static char    s_liq_json[2048];
static float   s_liq_pts[SP_LIQ_MAX_PTS][2];
static size_t  s_liq_pt_count = 0u;

static void liq_tool_rect(int idx, Rect *out)
{
    int col = idx % 2;
    int row = idx / 2;
    int x = 10 + col * 68;
    int y = 26 + row * 48;
    SetRect(out, (short)x, (short)y, (short)(x + 64), (short)(y + 42));
}

static void liq_paint_tools(void)
{
    static const char *const kShort[SP_LIQ_TOOL_COUNT] = {
        "Warp", "Recon", "Smooth", "Twirl", "Pucker",
        "Bloat", "Push L", "Freeze", "Thaw", "Lasso"
    };
    unsigned long fg = LabText();
    int i;
    font(9, bold, fg);
    label(10, 18, "Liquify Tools");
    for (i = 0; i < SP_LIQ_TOOL_COUNT; ++i) {
        Rect r;
        int act = (s_liq_ui.m->tool == i);
        liq_tool_rect(i, &r);
        bevel(r.left, r.top, r.right - r.left, r.bottom - r.top,
              act ? 0xCCD8EEu : LabSurface(), act ? 0 : 1);
        color(fg);
        font(9, act ? bold : normal, fg);
        clipped(r.left + 6, r.top + 25, r.right - r.left - 10, (char *)kShort[i]);
        if (act) {
            color(0x2266CCu);
            FrameRect(&r);
            color(fg);
        }
    }
}

static void liq_paint_sliders_labels(void)
{
    unsigned long bg = LabSurface();
    unsigned long fg = LabText();
    char buf[24];
    int rx = 392;
    /* Clear only label bands so live slider controls (y=38..56, 90..108,
     * 142..160, 194..212) are never overwritten with a flat fill rect. */
    boxFill(rx, 14, 138, 22, bg);
    boxFill(rx, 66, 138, 22, bg);
    boxFill(rx, 118, 138, 22, bg);
    boxFill(rx, 170, 138, 22, bg);
    boxFill(rx, 232, 138, 24, bg);
    color(fg);
    font(9, bold, fg);
    label(rx, 28, "Brush Size");
    label(rx, 80, "Density");
    label(rx, 132, "Pressure");
    label(rx, 184, "Rate");
    font(9, normal, fg);
    snprintf(buf, sizeof(buf), "%d px", s_liq_ui.m->size); label(rx + 84, 28, buf);
    snprintf(buf, sizeof(buf), "%d%%", s_liq_ui.m->density); label(rx + 84, 80, buf);
    snprintf(buf, sizeof(buf), "%d%%", s_liq_ui.m->pressure); label(rx + 84, 132, buf);
    snprintf(buf, sizeof(buf), "%d%%", s_liq_ui.m->rate); label(rx + 84, 184, buf);
    snprintf(buf, sizeof(buf), "Tool: %s", sp_studios_liquify_tool_name(s_liq_ui.m->tool));
    clipped(rx, 246, 136, buf);
}

static pascal void liq_slider_cb(ControlHandle ctrl, short part)
{
    long ref;
    int v;
    int clamped = 0;
    (void)part;
    if (!ctrl) return;
    ref = GetControlReference(ctrl);
    v = (int)GetControlValue(ctrl);
    if (ref == 1) {
        clamped = clamp_int(v, SP_LIQ_SIZE_MIN, SP_LIQ_SIZE_MAX);
        s_liq_ui.m->size = clamped;
    } else if (ref == 2) {
        clamped = clamp_int(v, 0, 100);
        s_liq_ui.m->density = clamped;
    } else if (ref == 3) {
        clamped = clamp_int(v, 0, 100);
        s_liq_ui.m->pressure = clamped;
    } else if (ref == 4) {
        clamped = clamp_int(v, 0, 100);
        s_liq_ui.m->rate = clamped;
    }
    SetPort(s_liq_ui.win);
    liq_paint_sliders_labels();
    if (ref >= 1 && ref <= 4) {
        RGBColor saved_bg;
        theme_bg_push(&saved_bg, LabSurface());
        if ((short)v != (short)clamped) {
            SetControlValue(ctrl, (short)clamped);
        }
        Draw1Control(ctrl);
        theme_bg_pop(&saved_bg);
        apply_theme_bg_color(LabSurface());
    }
}

static void liq_lc_cb(void *user, int nx, int ny, int dx, int dy, int phase)
{
    (void)user; (void)nx; (void)ny;
    if (phase == SHUI_LC_PHASE_DOWN) {
        s_liq_pt_count = 0u;
    } else if (s_liq_pt_count > 0u) {
        float px = s_liq_pts[s_liq_pt_count - 1u][0];
        float py = s_liq_pts[s_liq_pt_count - 1u][1];
        float ddx = (float)dx - px;
        float ddy = (float)dy - py;
        /* Deduplicate stationary holds so SP_LIQ_MAX_PTS is not saturated before dragging. */
        if (phase == SHUI_LC_PHASE_DRAG && (ddx * ddx + ddy * ddy) < 4.0f) {
            return;
        }
        if (phase == SHUI_LC_PHASE_UP && ddx == 0.0f && ddy == 0.0f) {
            return;
        }
    }
    if (s_liq_pt_count < SP_LIQ_MAX_PTS) {
        s_liq_pts[s_liq_pt_count][0] = (float)dx;
        s_liq_pts[s_liq_pt_count][1] = (float)dy;
        s_liq_pt_count++;
    }
}

static void liq_refresh_canvas(void)
{
    SetPort(s_liq_ui.win);
    shui_live_canvas_draw_mac(&s_liq_ui.lc, s_liq_ui.preview_gw,
                              s_liq_ui.preview_w, s_liq_ui.preview_h);
}

int sp_studios_ui_liquify_mac(SpLiquifyModel *m, uint64_t layer_id,
                              GWorldPtr initial_gw, int init_w, int init_h,
                              SpAppState *st, const SpStudiosCallbacks *cb)
{
    ShuiDialogLayoutOpts opts;
    ShuiRect cv_r;
    Rect wr, cr;
    Str255 t;
    GrafPtr saved_port;
    Boolean is_def = true;
    EventRecord ev;
    int done = 0, accepted = 0, session_active = 0;

    if (!m || !st || !cb || !cb->on_exec) return 0;

    /* Non-raster layer guard before calling liquify.begin. */
    if (st->selected_layer < st->layer_count &&
        sp_layer_is_non_raster(&st->layers[st->selected_layer])) {
        sp_state_set_status_notice(st, "Select a raster layer for Liquify.", 180u);
        return 0;
    }

    {
        int bn = sp_studios_fmt_liquify_begin(layer_id, s_liq_json, sizeof(s_liq_json));
        if (bn <= 0 || !cb->on_exec(cb->user, s_liq_json, (uint32_t)bn, "Starting Liquify...")) {
            sp_state_set_status_notice(st, "Liquify could not start.", 180u);
            return 0;
        }
        if (cb->on_wait_idle && !cb->on_wait_idle(cb->user, 600u)) {
            sp_state_set_status_notice(st, "Liquify begin failed or timed out.", 180u);
            return 0;
        }
        session_active = 1;
    }

    memset(&s_liq_ui, 0, sizeof(s_liq_ui));
    s_liq_ui.m = m;
    s_liq_ui.layer_id = layer_id;
    s_liq_ui.preview_gw = initial_gw;
    s_liq_ui.preview_w = init_w;
    s_liq_ui.preview_h = init_h;
    s_liq_ui.owns_gw = 0;

    memset(&opts, 0, sizeof(opts));
    opts.has_reset = 1;
    opts.screen_w = qd.screenBits.bounds.right;
    opts.screen_h = qd.screenBits.bounds.bottom;
    opts.req_w = 540;
    opts.req_h = 340;
    shui_dialog_state_init(&s_liq_ui.dst, SHUI_DLG_STUDIO, &opts);

    cv_r.x = 156;
    cv_r.y = 26;
    cv_r.w = 220;
    cv_r.h = 220;
    shui_live_canvas_init(&s_liq_ui.lc, cv_r,
                          (int)((st->doc_w > 0u) ? st->doc_w : 512u),
                          (int)((st->doc_h > 0u) ? st->doc_h : 512u));
    s_liq_ui.lc.on_pointer = liq_lc_cb;

    SetRect(&wr,
            s_liq_ui.dst.rects.window.x,
            s_liq_ui.dst.rects.window.y,
            (short)(s_liq_ui.dst.rects.window.x + s_liq_ui.dst.rects.window.w),
            (short)(s_liq_ui.dst.rects.window.y + s_liq_ui.dst.rects.window.h));
    if (wr.top < 42) OffsetRect(&wr, 0, (short)(42 - wr.top));

    GetPort(&saved_port);
    sp_state_modal_enter(st);
    if (CreateNewWindow(kModalClass, 0u, &wr, &s_liq_ui.win) != 0 || !s_liq_ui.win) {
        if (session_active) {
            int cn = sp_studios_fmt_liquify_cancel(s_liq_json, sizeof(s_liq_json));
            if (cn > 0) (void)cb->on_exec(cb->user, s_liq_json, (uint32_t)cn, NULL);
        }
        sp_state_modal_exit(st);
        SetPort(saved_port);
        return 0;
    }
    LabPString(t, "Liquify");
    SetWTitle(s_liq_ui.win, t);
    (void)SetThemeWindowBackground(s_liq_ui.win, 1, true);
    SetPort(s_liq_ui.win);

    /* Right brush sliders. */
    SetRect(&cr, 392, 38, 526, 56);
    s_liq_ui.sld_size = make_slider_ctrl(s_liq_ui.win, &cr, m->size,
                                         SP_LIQ_SIZE_MIN, SP_LIQ_SIZE_MAX, 1);
    SetRect(&cr, 392, 90, 526, 108);
    s_liq_ui.sld_dens = make_slider_ctrl(s_liq_ui.win, &cr, m->density, 0, 100, 2);
    SetRect(&cr, 392, 142, 526, 160);
    s_liq_ui.sld_pres = make_slider_ctrl(s_liq_ui.win, &cr, m->pressure, 0, 100, 3);
    SetRect(&cr, 392, 194, 526, 212);
    s_liq_ui.sld_rate = make_slider_ctrl(s_liq_ui.win, &cr, m->rate, 0, 100, 4);

    LabPString(t, "Reset");
    SetRect(&cr, s_liq_ui.dst.rects.reset_btn.x, s_liq_ui.dst.rects.reset_btn.y,
            (short)(s_liq_ui.dst.rects.reset_btn.x + s_liq_ui.dst.rects.reset_btn.w),
            (short)(s_liq_ui.dst.rects.reset_btn.y + s_liq_ui.dst.rects.reset_btn.h));
    s_liq_ui.btn_reset = NewControl(s_liq_ui.win, &cr, t, true, 0, 0, 1, kCtrlPushButton, 9);

    LabPString(t, "Cancel");
    SetRect(&cr, s_liq_ui.dst.rects.cancel_btn.x, s_liq_ui.dst.rects.cancel_btn.y,
            (short)(s_liq_ui.dst.rects.cancel_btn.x + s_liq_ui.dst.rects.cancel_btn.w),
            (short)(s_liq_ui.dst.rects.cancel_btn.y + s_liq_ui.dst.rects.cancel_btn.h));
    s_liq_ui.btn_cancel = NewControl(s_liq_ui.win, &cr, t, true, 0, 0, 1, kCtrlPushButton, 10);

    LabPString(t, "OK");
    SetRect(&cr, s_liq_ui.dst.rects.ok_btn.x, s_liq_ui.dst.rects.ok_btn.y,
            (short)(s_liq_ui.dst.rects.ok_btn.x + s_liq_ui.dst.rects.ok_btn.w),
            (short)(s_liq_ui.dst.rects.ok_btn.y + s_liq_ui.dst.rects.ok_btn.h));
    s_liq_ui.btn_ok = NewControl(s_liq_ui.win, &cr, t, true, 0, 0, 1, kCtrlPushButton, 11);
    if (s_liq_ui.btn_ok) {
        (void)SetControlData(s_liq_ui.btn_ok, 0, kDefaultBtnTag, sizeof(Boolean), &is_def);
    }

    if (!s_liq_ui.preview_gw && cb->on_fetch_thumb) {
        (void)cb->on_fetch_thumb(cb->user, &s_liq_ui.preview_gw,
                                 &s_liq_ui.preview_w, &s_liq_ui.preview_h);
    }

    ShowWindow(s_liq_ui.win);
    SelectWindow(s_liq_ui.win);

    while (!done) {
        unsigned delay = 4u;
        if (cb->on_cooperative_idle) {
            delay = cb->on_cooperative_idle(cb->user);
            if (delay == 0u || delay > 15u) delay = 2u;
        }
        if (!WaitNextEvent(everyEvent, &ev, delay, NULL)) continue;
        if (ev.what == updateEvt) {
            WindowPtr uw = (WindowPtr)ev.message;
            if (uw == s_liq_ui.win) {
                SetPort(s_liq_ui.win);
                BeginUpdate(s_liq_ui.win);
                boxFill(0, 0, s_liq_ui.dst.rects.window.w, s_liq_ui.dst.rects.window.h, LabSurface());
                liq_paint_tools();
                liq_refresh_canvas();
                liq_paint_sliders_labels();
                paint_footer_divider(s_liq_ui.dst.rects.window.w, s_liq_ui.dst.rects.footer.y - 2);
                draw_controls_on_theme_bg(s_liq_ui.win, LabSurface());
                EndUpdate(s_liq_ui.win);
            } else if (uw && cb->on_update) {
                cb->on_update(cb->user, uw);
            }
        } else if (ev.what == keyDown || ev.what == autoKey) {
            int ch = ev.message & 0xFF;
            if (ch == 13 || ch == 3) { accepted = 1; done = 1; }
            else if (ch == 27 || ((ev.modifiers & cmdKey) && ch == '.')) { accepted = 0; done = 1; }
        } else if (ev.what == mouseDown) {
            WindowPtr hit = NULL;
            short part = FindWindow(ev.where, &hit);
            if (hit != s_liq_ui.win) continue;
            if (part == inDrag) {
                Rect dr = qd.screenBits.bounds;
                dr.top += 20;
                DragWindow(s_liq_ui.win, ev.where, &dr);
            } else if (part == inContent) {
                Point local = ev.where;
                ControlHandle ctrl = NULL;
                int i, hit_tool = -1;
                SetPort(s_liq_ui.win);
                GlobalToLocal(&local);
                for (i = 0; i < SP_LIQ_TOOL_COUNT; ++i) {
                    Rect tr;
                    liq_tool_rect(i, &tr);
                    if (local.h >= tr.left && local.h < tr.right &&
                        local.v >= tr.top && local.v < tr.bottom) {
                        hit_tool = i;
                        break;
                    }
                }
                if (hit_tool >= 0) {
                    m->tool = hit_tool;
                    liq_paint_tools();
                    liq_paint_sliders_labels();
                } else if (shui_rect_contains(s_liq_ui.lc.view_rect, local.h, local.v)) {
                    (void)shui_live_canvas_pointer_event(&s_liq_ui.lc, local.h, local.v,
                                                         SHUI_LC_PHASE_DOWN);
                    while (StillDown()) {
                        Point mp;
                        GetMouse(&mp);
                        (void)shui_live_canvas_pointer_event(&s_liq_ui.lc, mp.h, mp.v,
                                                             SHUI_LC_PHASE_DRAG);
                    }
                    {
                        Point mp;
                        GetMouse(&mp);
                        (void)shui_live_canvas_pointer_event(&s_liq_ui.lc, mp.h, mp.v,
                                                             SHUI_LC_PHASE_UP);
                    }
                    if (s_liq_pt_count > 0u) {
                        int sn = sp_studios_fmt_liquify_stroke(m, s_liq_pts, s_liq_pt_count,
                                                               s_liq_json, sizeof(s_liq_json));
                        if (sn > 0 && cb->on_exec(cb->user, s_liq_json, (uint32_t)sn, NULL)) {
                            if (cb->on_wait_idle) (void)cb->on_wait_idle(cb->user, 300u);
                            if (cb->on_fetch_thumb) {
                                (void)cb->on_fetch_thumb(cb->user, &s_liq_ui.preview_gw,
                                                         &s_liq_ui.preview_w, &s_liq_ui.preview_h);
                            }
                            liq_refresh_canvas();
                        }
                    }
                } else if (FindControl(local, s_liq_ui.win, &ctrl) && ctrl) {
                    long ref = GetControlReference(ctrl);
                    RGBColor saved_bg;
                    if (ref >= 1 && ref <= 4) {
                        ControlActionUPP upp = NewControlActionUPP(liq_slider_cb);
                        theme_bg_push(&saved_bg, LabSurface());
                        (void)TrackControl(ctrl, local, upp);
                        liq_slider_cb(ctrl, 0);
                        theme_bg_pop(&saved_bg);
                        if (upp) DisposeControlActionUPP(upp);
                    } else {
                        short hit_part;
                        theme_bg_push(&saved_bg, LabSurface());
                        hit_part = TrackControl(ctrl, local, NULL);
                        theme_bg_pop(&saved_bg);
                        if (hit_part) {
                            if (ref == 9) {
                                int cn = sp_studios_fmt_liquify_cancel(s_liq_json, sizeof(s_liq_json));
                                if (cn > 0) (void)cb->on_exec(cb->user, s_liq_json, (uint32_t)cn, NULL);
                                if (cb->on_wait_idle) (void)cb->on_wait_idle(cb->user, 300u);
                                cn = sp_studios_fmt_liquify_begin(layer_id, s_liq_json, sizeof(s_liq_json));
                                if (cn > 0) (void)cb->on_exec(cb->user, s_liq_json, (uint32_t)cn, NULL);
                                if (cb->on_wait_idle) (void)cb->on_wait_idle(cb->user, 300u);
                                if (cb->on_fetch_thumb) {
                                    (void)cb->on_fetch_thumb(cb->user, &s_liq_ui.preview_gw,
                                                             &s_liq_ui.preview_w, &s_liq_ui.preview_h);
                                }
                                liq_refresh_canvas();
                            } else if (ref == 10) {
                                accepted = 0; done = 1;
                            } else if (ref == 11) {
                                accepted = 1; done = 1;
                            }
                        }
                    }
                }
            }
        }
    }

    if (session_active) {
        int en = accepted ? sp_studios_fmt_liquify_commit(s_liq_json, sizeof(s_liq_json))
                          : sp_studios_fmt_liquify_cancel(s_liq_json, sizeof(s_liq_json));
        if (en > 0) {
            (void)cb->on_exec(cb->user, s_liq_json, (uint32_t)en,
                              accepted ? "Applying Liquify..." : NULL);
            if (accepted && cb->on_wait_idle) {
                (void)cb->on_wait_idle(cb->user, 300u);
            }
        }
    }

    KillControls(s_liq_ui.win);
    DisposeWindow(s_liq_ui.win);
    s_liq_ui.win = NULL;
    sp_state_modal_exit(st);
    drain_updates(saved_port, cb);
    return accepted;
}

#endif /* !SP_HOST_TEST */
