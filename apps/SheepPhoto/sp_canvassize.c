#include "sp_canvassize.h"
#include "sp_dialog.h"

#include <stdio.h>
#include <string.h>

static const char *const kAnchorKeys[9] = {
    "topLeft",    "top",    "topRight",
    "left",       "center", "right",
    "bottomLeft", "bottom", "bottomRight"
};

static const char *const kExtLabels[5] = {
    "Transparent", "White", "Black", "Foreground", "Background"
};

int sp_canvassize_clamp_dim(int d)
{
    if (d < SP_CANVASSIZE_MIN) return SP_CANVASSIZE_MIN;
    if (d > SP_CANVASSIZE_MAX) return SP_CANVASSIZE_MAX;
    return d;
}

void sp_canvassize_init(SpCanvasSizeModel *m, int cur_w, int cur_h)
{
    if (!m) return;
    memset(m, 0, sizeof(*m));
    m->cur_w = sp_canvassize_clamp_dim(cur_w);
    m->cur_h = sp_canvassize_clamp_dim(cur_h);
    m->new_w = m->cur_w;
    m->new_h = m->cur_h;
    m->relative = 0;
    m->anchor = SP_ANCHOR_CENTER;
    m->extension_color = SP_EXT_TRANSPARENT;
}

void sp_canvassize_set_relative(SpCanvasSizeModel *m, int relative)
{
    int rel = relative ? 1 : 0;
    if (!m || m->relative == rel) return;
    if (rel) {
        m->new_w = m->new_w - m->cur_w;
        m->new_h = m->new_h - m->cur_h;
    } else {
        m->new_w = sp_canvassize_clamp_dim(m->cur_w + m->new_w);
        m->new_h = sp_canvassize_clamp_dim(m->cur_h + m->new_h);
    }
    m->relative = rel;
}

void sp_canvassize_effective_dims(const SpCanvasSizeModel *m, int *out_w, int *out_h)
{
    int w, h;
    if (!m) {
        if (out_w) *out_w = 1;
        if (out_h) *out_h = 1;
        return;
    }
    if (m->relative) {
        w = sp_canvassize_clamp_dim(m->cur_w + m->new_w);
        h = sp_canvassize_clamp_dim(m->cur_h + m->new_h);
    } else {
        w = sp_canvassize_clamp_dim(m->new_w);
        h = sp_canvassize_clamp_dim(m->new_h);
    }
    if (out_w) *out_w = w;
    if (out_h) *out_h = h;
}

const char *sp_canvassize_anchor_key(int anchor_idx)
{
    if (anchor_idx < 0 || anchor_idx > 8) return "center";
    return kAnchorKeys[anchor_idx];
}

int sp_canvassize_anchor_from_key(const char *key)
{
    int i;
    if (!key) return SP_ANCHOR_CENTER;
    for (i = 0; i < 9; ++i) {
        if (strcmp(key, kAnchorKeys[i]) == 0) return i;
    }
    return SP_ANCHOR_CENTER;
}

const char *sp_canvassize_ext_label(int ext_idx)
{
    if (ext_idx < 0 || ext_idx > 4) return kExtLabels[0];
    return kExtLabels[ext_idx];
}

/* Matches apps/SheepPhoto/engine/src/engine.rs exec_document_canvas_size verbatim. */
void sp_canvassize_anchor_offset(int cur_w, int cur_h, int new_w, int new_h,
                                 int anchor_idx, int *out_dx, int *out_dy)
{
    int dw = new_w - cur_w;
    int dh = new_h - cur_h;
    int dx = dw / 2;
    int dy = dh / 2;
    switch (anchor_idx) {
    case SP_ANCHOR_TOP_LEFT:     dx = 0;      dy = 0;      break;
    case SP_ANCHOR_TOP:          dx = dw / 2; dy = 0;      break;
    case SP_ANCHOR_TOP_RIGHT:    dx = dw;     dy = 0;      break;
    case SP_ANCHOR_LEFT:         dx = 0;      dy = dh / 2; break;
    case SP_ANCHOR_CENTER:       dx = dw / 2; dy = dh / 2; break;
    case SP_ANCHOR_RIGHT:        dx = dw;     dy = dh / 2; break;
    case SP_ANCHOR_BOTTOM_LEFT:  dx = 0;      dy = dh;     break;
    case SP_ANCHOR_BOTTOM:       dx = dw / 2; dy = dh;     break;
    case SP_ANCHOR_BOTTOM_RIGHT: dx = dw;     dy = dh;     break;
    default:                     dx = dw / 2; dy = dh / 2; break;
    }
    if (out_dx) *out_dx = dx;
    if (out_dy) *out_dy = dy;
}

int sp_canvassize_hit_anchor(int grid_x, int grid_y, int cell_size, int px, int py)
{
    int col, row;
    if (cell_size <= 0) return -1;
    if (px < grid_x || py < grid_y) return -1;
    if (px >= grid_x + cell_size * 3 || py >= grid_y + cell_size * 3) return -1;
    col = (px - grid_x) / cell_size;
    row = (py - grid_y) / cell_size;
    if (col < 0 || col > 2 || row < 0 || row > 2) return -1;
    return row * 3 + col;
}

int sp_canvassize_parse_dim_str(const char *s, int allow_neg, int *out_val)
{
    int neg = 0;
    int saw = 0;
    long acc = 0;
    if (!s || !out_val) return 0;
    while (*s == ' ' || *s == '\t') s++;
    if (*s == '-') {
        if (!allow_neg) return 0;
        neg = 1;
        s++;
    } else if (*s == '+') {
        s++;
    }
    while (*s >= '0' && *s <= '9') {
        saw = 1;
        acc = acc * 10L + (long)(*s - '0');
        if (acc > 100000L) acc = 100000L;
        s++;
    }
    while (*s == ' ' || *s == '\t') s++;
    if (!saw || *s != '\0') return 0;
    if (neg) acc = -acc;
    *out_val = (int)acc;
    return 1;
}

/* --- Exact JSON encoding matching engine/src/engine.rs (zero %f/%g/%llu) --- */

int sp_canvassize_encode_params_json(const SpCanvasSizeModel *m, char *out, size_t cap)
{
    int w, h, n;
    char wb[24], hb[24];
    if (!m || !out || cap < 48u) return -1;
    sp_canvassize_effective_dims(m, &w, &h);
    sp_fmt_u64(wb, (uint64_t)w);
    sp_fmt_u64(hb, (uint64_t)h);
    n = snprintf(out, cap, "{\"w\":%s,\"h\":%s,\"anchor\":\"%s\"}",
                 wb, hb, sp_canvassize_anchor_key(m->anchor));
    return (n > 0 && (size_t)n < cap) ? n : -1;
}

int sp_canvassize_encode_exec_json(const SpCanvasSizeModel *m, char *out, size_t cap)
{
    char pbuf[128];
    int plen, n;
    if (!m || !out || cap < 80u) return -1;
    plen = sp_canvassize_encode_params_json(m, pbuf, sizeof(pbuf));
    if (plen < 0) return -1;
    n = snprintf(out, cap, "{\"cmd\":\"document.canvasSize\",\"params\":%s}", pbuf);
    return (n > 0 && (size_t)n < cap) ? n : -1;
}

/* --- Classic Mac OS 9 QuickDraw Canvas Size modal dialog (340 x 308) --- */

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
    kCsModalClass = 4u,
    kCsPopupTag   = 'mhan',
    kCsDefaultTag = 'dflt',
    kCsMenuId     = 981,
    kCsGridX      = 208,
    kCsGridY      = 72,
    kCsCellPx     = 34
};

typedef struct {
    WindowPtr win;
    SpCanvasSizeModel *model;
    TEHandle te_w;
    TEHandle te_h;
    int active_te; /* 0=width, 1=height */
    ControlHandle chk_rel;
    MenuHandle    ext_menu;
    ControlHandle pop_ext;
    ControlHandle btn_cancel;
    ControlHandle btn_ok;
} SpCanvasSizeUi;

static void fmt_signed_i32(char buf[24], int v)
{
    if (v < 0) {
        char tmp[24];
        size_t n = sp_fmt_u64(tmp, (uint64_t)(-(int64_t)v));
        if (n > 22u) n = 22u;
        buf[0] = '-';
        memcpy(buf + 1, tmp, n);
        buf[n + 1u] = '\0';
    } else {
        sp_fmt_u64(buf, (uint64_t)v);
    }
}

static void cs_set_te_int(TEHandle te, int val)
{
    char buf[24];
    if (!te) return;
    fmt_signed_i32(buf, val);
    TESetText(buf, (long)strlen(buf), te);
}

static void cs_pull_fields(SpCanvasSizeUi *ui)
{
    TEHandle tes[2] = {ui->te_w, ui->te_h};
    int *dst[2] = {&ui->model->new_w, &ui->model->new_h};
    int i;
    for (i = 0; i < 2; ++i) {
        char buf[32];
        int parsed = 0;
        long len;
        CharsHandle ch;
        if (!tes[i]) continue;
        ch = TEGetText(tes[i]);
        len = (long)(*tes[i])->teLength;
        if (len < 0) len = 0;
        if (len >= (long)sizeof(buf)) len = (long)sizeof(buf) - 1;
        if (ch && *ch && len > 0) memcpy(buf, *ch, (size_t)len);
        buf[len] = '\0';
        if (sp_canvassize_parse_dim_str(buf, ui->model->relative, &parsed)) {
            if (ui->model->relative) {
                if (parsed < -SP_CANVASSIZE_MAX) parsed = -SP_CANVASSIZE_MAX;
                if (parsed > SP_CANVASSIZE_MAX)  parsed = SP_CANVASSIZE_MAX;
            } else {
                parsed = sp_canvassize_clamp_dim(parsed);
            }
            *dst[i] = parsed;
        }
    }
}

static void cs_draw_arrow(int cx, int cy, int dx, int dy)
{
    /* Draw short directional arrow centered at (cx, cy) pointing along (dx, dy) in {-1,0,1}. */
    int tx = cx + dx * 7;
    int ty = cy + dy * 7;
    int sx = cx - dx * 6;
    int sy = cy - dy * 6;
    MoveTo((short)sx, (short)sy);
    LineTo((short)tx, (short)ty);
    if (dx != 0 && dy == 0) {
        MoveTo((short)tx, (short)ty); LineTo((short)(tx - dx * 3), (short)(ty - 3));
        MoveTo((short)tx, (short)ty); LineTo((short)(tx - dx * 3), (short)(ty + 3));
    } else if (dx == 0 && dy != 0) {
        MoveTo((short)tx, (short)ty); LineTo((short)(tx - 3), (short)(ty - dy * 3));
        MoveTo((short)tx, (short)ty); LineTo((short)(tx + 3), (short)(ty - dy * 3));
    } else if (dx != 0 && dy != 0) {
        MoveTo((short)tx, (short)ty); LineTo((short)(tx - dx * 4), (short)ty);
        MoveTo((short)tx, (short)ty); LineTo((short)tx, (short)(ty - dy * 4));
    }
}

static void cs_paint_anchor_grid(SpCanvasSizeUi *ui)
{
    int sel_c = ui->model->anchor % 3;
    int sel_r = ui->model->anchor / 3;
    int eff_w, eff_h;
    int grow_x, grow_y;
    int r, c;
    unsigned long sel_bg = labSelection(0);
    unsigned long sel_fg = labSelection(1);

    sp_canvassize_effective_dims(ui->model, &eff_w, &eff_h);
    grow_x = (eff_w < ui->model->cur_w) ? -1 : 1;
    grow_y = (eff_h < ui->model->cur_h) ? -1 : 1;

    for (r = 0; r < 3; ++r) {
        for (c = 0; c < 3; ++c) {
            int idx = r * 3 + c;
            int x = kCsGridX + c * kCsCellPx;
            int y = kCsGridY + r * kCsCellPx;
            int cx = x + kCsCellPx / 2;
            int cy = y + kCsCellPx / 2;
            Rect cr;
            SetRect(&cr, (short)x, (short)y, (short)(x + kCsCellPx), (short)(y + kCsCellPx));
            if (idx == ui->model->anchor) {
                boxFill(x + 1, y + 1, kCsCellPx - 2, kCsCellPx - 2, sel_bg);
                /* Inner solid marker representing the anchored canvas. */
                boxFill(cx - 5, cy - 5, 10, 10, sel_fg);
            } else {
                boxFill(x + 1, y + 1, kCsCellPx - 2, kCsCellPx - 2, paper);
                if (c >= sel_c - 1 && c <= sel_c + 1 && r >= sel_r - 1 && r <= sel_r + 1) {
                    int adx = (c - sel_c) * grow_x;
                    int ady = (r - sel_r) * grow_y;
                    ForeColor(blackColor);
                    cs_draw_arrow(cx, cy, adx, ady);
                }
            }
            ForeColor(blackColor);
            FrameRect(&cr);
        }
    }
    ForeColor(blackColor);
    BackColor(whiteColor);
}

static void cs_paint_dynamic(SpCanvasSizeUi *ui)
{
    unsigned long bg = LabSurface();
    unsigned long fg = LabText();
    int eff_w, eff_h;
    char wb[24], hb[24], line[80];

    sp_canvassize_effective_dims(ui->model, &eff_w, &eff_h);
    boxFill(14, 178, 180, 22, bg);
    sp_fmt_u64(wb, (uint64_t)eff_w);
    sp_fmt_u64(hb, (uint64_t)eff_h);
    snprintf(line, sizeof(line), "New: %s x %s px", wb, hb);
    font(9, bold, fg);
    label(14, 194, line);

    cs_paint_anchor_grid(ui);
    ForeColor(blackColor);
    BackColor(whiteColor);
}

static void cs_paint_te_box(TEHandle te, int x, int y, int w, int h, int focused)
{
    Rect vr;
    boxFill(x, y, w, h, paper);
    LabFieldFrame(x, y, w, h, focused);
    if (te) {
        vr = (*te)->viewRect;
        TEUpdate(&vr, te);
    }
}

static void cs_paint(SpCanvasSizeUi *ui)
{
    unsigned long bg = LabSurface();
    unsigned long fg = LabText();
    char wb[24], hb[24], line[80];

    boxFill(0, 0, SP_CANVASSIZE_DLG_W, SP_CANVASSIZE_DLG_H, bg);
    font(11, bold, fg);
    label(14, 21, "Canvas Size");
    boxFill(10, 29, SP_CANVASSIZE_DLG_W - 20, 1, shade);

    sp_fmt_u64(wb, (uint64_t)ui->model->cur_w);
    sp_fmt_u64(hb, (uint64_t)ui->model->cur_h);
    snprintf(line, sizeof(line), "Current Size: %s x %s px", wb, hb);
    font(9, normal, fg);
    label(14, 48, line);

    label(208, 64, "Anchor:");
    label(14, 88, "Width:");
    label(160, 88, "px");
    label(14, 118, "Height:");
    label(160, 118, "px");

    cs_paint_te_box(ui->te_w, 74, 74, 80, 20, ui->active_te == 0);
    cs_paint_te_box(ui->te_h, 74, 104, 80, 20, ui->active_te == 1);

    label(14, 232, "Extension:");
    cs_paint_dynamic(ui);
    boxFill(10, 256, SP_CANVASSIZE_DLG_W - 20, 1, shade);
    {
        RGBColor saved_bg;
        theme_bg_push(&saved_bg);
        DrawControls(ui->win);
        theme_bg_pop(&saved_bg);
    }
}

static void cs_set_focus(SpCanvasSizeUi *ui, int which)
{
    TEHandle prev = (ui->active_te == 0) ? ui->te_w : ui->te_h;
    TEHandle next = (which == 0) ? ui->te_w : ui->te_h;
    if (ui->active_te == which) return;
    if (prev) TEDeactivate(prev);
    ui->active_te = which;
    if (next) {
        TEActivate(next);
        TESetSelect(0, (*next)->teLength, next);
    }
    SetPort(ui->win);
    cs_paint_te_box(ui->te_w, 74, 74, 80, 20, ui->active_te == 0);
    cs_paint_te_box(ui->te_h, 74, 104, 80, 20, ui->active_te == 1);
}

int sp_canvassize_run_modal(SpCanvasSizeModel *m, SpAppState *st,
                            const SpCanvasSizeCallbacks *cb)
{
    SpCanvasSizeUi ui;
    Rect screen, r, vr;
    Str255 t;
    Boolean is_def = true;
    GrafPtr saved_port;
    EventRecord ev;
    int i, done = 0, accepted = 0;

    if (!m || !st) return 0;
    memset(&ui, 0, sizeof(ui));
    ui.model = m;

    screen = qd.screenBits.bounds;
    SetRect(&r,
            (short)((screen.right - SP_CANVASSIZE_DLG_W) / 2),
            (short)((screen.bottom - SP_CANVASSIZE_DLG_H + 24) / 2),
            (short)((screen.right + SP_CANVASSIZE_DLG_W) / 2),
            (short)((screen.bottom + SP_CANVASSIZE_DLG_H + 24) / 2));
    if (r.top < 42) OffsetRect(&r, 0, (short)(42 - r.top));

    GetPort(&saved_port);
    sp_state_modal_enter(st);
    if (CreateNewWindow(kCsModalClass, 0u, &r, &ui.win) != 0 || !ui.win) {
        sp_state_modal_exit(st);
        SetPort(saved_port);
        return 0;
    }
    LabPString(t, "Canvas Size");
    SetWTitle(ui.win, t);
    (void)SetThemeWindowBackground(ui.win, 1, true);
    SetPort(ui.win);

    SetRect(&vr, 78, 76, 150, 92);
    ui.te_w = TENew(&vr, &vr);
    SetRect(&vr, 78, 106, 150, 122);
    ui.te_h = TENew(&vr, &vr);
    cs_set_te_int(ui.te_w, m->new_w);
    cs_set_te_int(ui.te_h, m->new_h);
    if (ui.te_w) {
        TEActivate(ui.te_w);
        TESetSelect(0, (*ui.te_w)->teLength, ui.te_w);
    }

    LabPString(t, "Relative");
    SetRect(&r, 14, 136, 118, 156);
    ui.chk_rel = NewControl(ui.win, &r, t, true, (short)(m->relative ? 1 : 0), 0, 1, SP_CTRL_CHECK_BOX, 1);

    ui.ext_menu = NewMenu(kCsMenuId, (ConstStr255Param)"\000");
    if (ui.ext_menu) {
        for (i = 0; i < 5; ++i) {
            LabPString(t, kExtLabels[i]);
            AppendMenu(ui.ext_menu, t);
        }
        InsertMenu(ui.ext_menu, -1);
    }
    SetRect(&r, 88, 218, 234, 238);
    ui.pop_ext = NewControl(ui.win, &r, (ConstStr255Param)"\000", true,
                            0, kCsMenuId, 0, SP_CTRL_POPUP_BUTTON, 2);
    if (ui.pop_ext && ui.ext_menu) {
        (void)SetControlData(ui.pop_ext, 0, kCsPopupTag, sizeof(MenuHandle), &ui.ext_menu);
        SetControlMaximum(ui.pop_ext, 5);
        SetControlValue(ui.pop_ext, 1);
        /* engine.rs exec_document_canvas_size supports transparent extension only. */
        HiliteControl(ui.pop_ext, 255);
    }

    LabPString(t, "Cancel");
    SetRect(&r, 190, 268, 254, 290);
    ui.btn_cancel = NewControl(ui.win, &r, t, true, 0, 0, 1, SP_CTRL_PUSH_BUTTON, 10);
    LabPString(t, "OK");
    SetRect(&r, 264, 268, 326, 290);
    ui.btn_ok = NewControl(ui.win, &r, t, true, 0, 0, 1, SP_CTRL_PUSH_BUTTON, 11);
    if (ui.btn_ok) {
        (void)SetControlData(ui.btn_ok, 0, kCsDefaultTag, sizeof(Boolean), &is_def);
    }

    ShowWindow(ui.win);
    SelectWindow(ui.win);

    while (!done) {
        unsigned delay = 4u;
        TEHandle act = (ui.active_te == 0) ? ui.te_w : ui.te_h;
        if (act) TEIdle(act);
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
                cs_paint(&ui);
                EndUpdate(ui.win);
            } else if (uw && cb && cb->on_update) {
                cb->on_update(cb->user, uw);
            }
        } else if (ev.what == keyDown || ev.what == autoKey) {
            int ch = ev.message & 0xFF;
            if (ch == 13 || ch == 3) { accepted = 1; done = 1; }
            else if (ch == 27 || ((ev.modifiers & cmdKey) && ch == '.')) { accepted = 0; done = 1; }
            else if (ch == 9) { cs_set_focus(&ui, ui.active_te ? 0 : 1); }
            else if (act) {
                int ok_char = ((ch >= '0' && ch <= '9') || ch == 8 ||
                               (ch >= 28 && ch <= 31) ||
                               (m->relative && (ch == '-' || ch == '+')));
                if (ok_char && (ch == 8 || (ch >= 28 && ch <= 31) || (*act)->teLength < 6)) {
                    SetPort(ui.win);
                    TEKey((short)ch, act);
                    cs_pull_fields(&ui);
                    cs_paint_dynamic(&ui);
                }
            }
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
                SetPort(ui.win);
                GlobalToLocal(&local);
                if (FindControl(local, ui.win, &ctrl) && ctrl) {
                    long ref = GetControlReference(ctrl);
                    RGBColor saved_bg;
                    short cpart;
                    theme_bg_push(&saved_bg);
                    cpart = TrackControl(ctrl, local, NULL);
                    theme_bg_pop(&saved_bg);
                    if (ref == 1 && cpart) {
                        cs_pull_fields(&ui);
                        sp_canvassize_set_relative(m, !m->relative);
                        theme_bg_push(&saved_bg);
                        SetControlValue(ctrl, (short)(m->relative ? 1 : 0));
                        theme_bg_pop(&saved_bg);
                        cs_set_te_int(ui.te_w, m->new_w);
                        cs_set_te_int(ui.te_h, m->new_h);
                        cs_paint_te_box(ui.te_w, 74, 74, 80, 20, ui.active_te == 0);
                        cs_paint_te_box(ui.te_h, 74, 104, 80, 20, ui.active_te == 1);
                        cs_paint_dynamic(&ui);
                    } else if (ref == 10 && cpart) {
                        accepted = 0; done = 1;
                    } else if (ref == 11 && cpart) {
                        accepted = 1; done = 1;
                    }
                } else if (local.h >= 74 && local.h <= 154 && local.v >= 74 && local.v <= 94) {
                    cs_set_focus(&ui, 0);
                    if (ui.te_w) TEClick(local, (Boolean)((ev.modifiers & shiftKey) != 0), ui.te_w);
                } else if (local.h >= 74 && local.h <= 154 && local.v >= 104 && local.v <= 124) {
                    cs_set_focus(&ui, 1);
                    if (ui.te_h) TEClick(local, (Boolean)((ev.modifiers & shiftKey) != 0), ui.te_h);
                } else {
                    int a = sp_canvassize_hit_anchor(kCsGridX, kCsGridY, kCsCellPx,
                                                     local.h, local.v);
                    if (a >= 0) {
                        m->anchor = a;
                        cs_paint_anchor_grid(&ui);
                    }
                }
            }
        }
    }

    if (accepted) {
        int ew, eh;
        cs_pull_fields(&ui);
        sp_canvassize_effective_dims(m, &ew, &eh);
        m->relative = 0;
        m->new_w = ew;
        m->new_h = eh;
    }

    if (ui.te_w) TEDispose(ui.te_w);
    if (ui.te_h) TEDispose(ui.te_h);
    KillControls(ui.win);
    if (ui.ext_menu) { DeleteMenu(kCsMenuId); DisposeMenu(ui.ext_menu); }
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
    return accepted;
}

#endif /* !SP_HOST_TEST */
