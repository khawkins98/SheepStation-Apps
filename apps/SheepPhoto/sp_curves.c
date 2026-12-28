#include "sp_curves.h"
#include "sp_dialog.h"

#include <stdio.h>
#include <string.h>

static void set_identity_ch(SpCurvesChannel *c)
{
    c->count = 2u;
    c->pts[0].x = 0;   c->pts[0].y = 0;
    c->pts[1].x = 255; c->pts[1].y = 255;
}

static int clamp255(int v)
{
    if (v < 0) return 0;
    if (v > 255) return 255;
    return v;
}

void sp_curves_init(SpCurvesModel *m)
{
    int i;
    if (!m) return;
    memset(m, 0, sizeof(*m));
    for (i = 0; i < 4; ++i) set_identity_ch(&m->ch[i]);
    m->active_channel = 0;
    m->selected_pt = 0;
    m->preview_enabled = 1;
}

void sp_curves_reset_channel(SpCurvesModel *m, int ch)
{
    if (!m || ch < 0 || ch > 3) return;
    set_identity_ch(&m->ch[ch]);
    if (m->active_channel == ch) m->selected_pt = 0;
}

void sp_curves_reset_all(SpCurvesModel *m)
{
    int i;
    if (!m) return;
    for (i = 0; i < 4; ++i) set_identity_ch(&m->ch[i]);
    m->selected_pt = 0;
}

int sp_curves_channel_is_identity(const SpCurvesChannel *c)
{
    if (!c) return 1;
    return (c->count == 2u &&
            c->pts[0].x == 0 && c->pts[0].y == 0 &&
            c->pts[1].x == 255 && c->pts[1].y == 255);
}

int sp_curves_add_point(SpCurvesChannel *c, int x, int y)
{
    uint32_t i, ins;
    if (!c || c->count >= SP_CURVES_MAX_POINTS || c->count < 2u) return -1;
    x = clamp255(x);
    y = clamp255(y);
    /* Endpoints already exist at x=0 and x=255; keep interior x strictly monotonic. */
    if (x <= 0 || x >= 255) return -1;
    for (i = 0; i < c->count; ++i) {
        if (c->pts[i].x == x) {
            c->pts[i].y = y;
            return (int)i;
        }
    }
    ins = c->count;
    for (i = 0; i < c->count; ++i) {
        if (x < c->pts[i].x) { ins = i; break; }
    }
    for (i = c->count; i > ins; --i) {
        c->pts[i] = c->pts[i - 1u];
    }
    c->pts[ins].x = x;
    c->pts[ins].y = y;
    c->count++;
    return (int)ins;
}

int sp_curves_move_point(SpCurvesChannel *c, int idx, int new_x, int new_y)
{
    int min_x, max_x;
    if (!c || idx < 0 || (uint32_t)idx >= c->count || c->count < 2u) return 0;
    new_y = clamp255(new_y);
    if (idx == 0) {
        c->pts[0].x = 0;
        c->pts[0].y = new_y;
        return 1;
    }
    if ((uint32_t)idx == c->count - 1u) {
        c->pts[idx].x = 255;
        c->pts[idx].y = new_y;
        return 1;
    }
    min_x = c->pts[idx - 1].x + 1;
    max_x = c->pts[idx + 1].x - 1;
    if (new_x < min_x) new_x = min_x;
    if (new_x > max_x) new_x = max_x;
    c->pts[idx].x = new_x;
    c->pts[idx].y = new_y;
    return 1;
}

int sp_curves_delete_point(SpCurvesChannel *c, int idx)
{
    uint32_t i;
    if (!c || c->count <= 2u || idx <= 0 || (uint32_t)idx >= c->count - 1u) return 0;
    for (i = (uint32_t)idx; i + 1u < c->count; ++i) {
        c->pts[i] = c->pts[i + 1u];
    }
    c->count--;
    return 1;
}

int sp_curves_hit_point(const SpCurvesChannel *c, int grid_x, int grid_y,
                        int grid_size, int px, int py, int tol)
{
    uint32_t i;
    if (!c || grid_size <= 1) return -1;
    for (i = 0; i < c->count; ++i) {
        int gx = grid_x + (c->pts[i].x * grid_size) / 255;
        int gy = grid_y + grid_size - (c->pts[i].y * grid_size) / 255;
        int dx = px - gx;
        int dy = py - gy;
        if (dx >= -tol && dx <= tol && dy >= -tol && dy <= tol) {
            return (int)i;
        }
    }
    return -1;
}

/* Fritsch-Carlson monotone Hermite cubic spline (zero overshoot). */
int sp_curves_eval(const SpCurvesChannel *c, int x)
{
    float d[SP_CURVES_MAX_POINTS];
    float m[SP_CURVES_MAX_POINTS];
    uint32_t n, i, seg;
    float xf, h, t, t2, t3, h00, h10, h01, h11, y;

    if (!c || c->count == 0) return clamp255(x);
    n = c->count;
    if (n > SP_CURVES_MAX_POINTS) n = SP_CURVES_MAX_POINTS;
    xf = (float)clamp255(x);
    if (n == 1u) return clamp255(c->pts[0].y);
    if (xf <= (float)c->pts[0].x) return clamp255(c->pts[0].y);
    if (xf >= (float)c->pts[n - 1u].x) return clamp255(c->pts[n - 1u].y);
    if (n == 2u) {
        float span = (float)(c->pts[1].x - c->pts[0].x);
        if (span <= 0.0f) return clamp255(c->pts[0].y);
        t = (xf - (float)c->pts[0].x) / span;
        y = (float)c->pts[0].y + t * (float)(c->pts[1].y - c->pts[0].y);
        return clamp255((int)(y + 0.5f));
    }

    for (i = 0; i + 1u < n; ++i) {
        float dx = (float)(c->pts[i + 1u].x - c->pts[i].x);
        d[i] = (dx > 0.0f) ? ((float)(c->pts[i + 1u].y - c->pts[i].y) / dx) : 0.0f;
    }

    m[0] = d[0];
    m[n - 1u] = d[n - 2u];
    for (i = 1u; i + 1u < n; ++i) {
        if (d[i - 1u] * d[i] <= 0.0f) {
            m[i] = 0.0f;
        } else {
            m[i] = (d[i - 1u] + d[i]) * 0.5f;
        }
    }

    /* Enforce monotonicity constraint. */
    for (i = 0; i + 1u < n; ++i) {
        if (d[i] == 0.0f) {
            m[i] = 0.0f;
            m[i + 1u] = 0.0f;
        } else {
            float a = m[i] / d[i];
            float b = m[i + 1u] / d[i];
            float s2 = a * a + b * b;
            if (s2 > 9.0f) {
                /* For a >= 0, b >= 0: (a+b)^2 >= a^2+b^2 so 3/(a+b) <= 3/sqrt(a^2+b^2),
                   strictly enforcing Fritsch-Carlson monotonicity without libm sqrtf. */
                float sum_ab = a + b;
                float tau = (sum_ab > 0.0f) ? (3.0f / sum_ab) : 0.0f;
                if (tau > 0.0f && tau < 1.0f) {
                    m[i] = tau * a * d[i];
                    m[i + 1u] = tau * b * d[i];
                }
            }
        }
    }

    seg = 0;
    for (i = 0; i + 1u < n; ++i) {
        if (xf >= (float)c->pts[i].x && xf <= (float)c->pts[i + 1u].x) {
            seg = i;
            break;
        }
    }
    h = (float)(c->pts[seg + 1u].x - c->pts[seg].x);
    if (h <= 0.0f) return clamp255(c->pts[seg].y);
    t = (xf - (float)c->pts[seg].x) / h;
    t2 = t * t;
    t3 = t2 * t;
    h00 = 2.0f * t3 - 3.0f * t2 + 1.0f;
    h10 = t3 - 2.0f * t2 + t;
    h01 = -2.0f * t3 + 3.0f * t2;
    h11 = t3 - t2;
    y = h00 * (float)c->pts[seg].y + h10 * h * m[seg] +
        h01 * (float)c->pts[seg + 1u].y + h11 * h * m[seg + 1u];
    return clamp255((int)(y + ((y >= 0.0f) ? 0.5f : -0.5f)));
}

void sp_curves_build_lut(const SpCurvesChannel *c, uint8_t lut[256])
{
    int i;
    if (!lut) return;
    for (i = 0; i < 256; ++i) {
        lut[i] = (uint8_t)sp_curves_eval(c, i);
    }
}

/* --- Exact JSON encoding matching engine/src/adjust.rs (zero %f/%llu) --- */

static int fmt_curve_array(const SpCurvesChannel *c, char *out, size_t cap)
{
    size_t pos = 0;
    uint32_t i;
    if (!c || c->count < 2u || !out || cap < 16u) return -1;
    out[pos++] = '[';
    for (i = 0; i < c->count; ++i) {
        char xb[24], yb[24];
        int n;
        sp_fmt_u64(xb, (uint64_t)clamp255(c->pts[i].x));
        sp_fmt_u64(yb, (uint64_t)clamp255(c->pts[i].y));
        n = snprintf(out + pos, cap - pos, "%s[%s,%s]", (i > 0u) ? "," : "", xb, yb);
        if (n <= 0 || (size_t)n >= cap - pos) return -1;
        pos += (size_t)n;
    }
    if (pos + 2u > cap) return -1;
    out[pos++] = ']';
    out[pos] = '\0';
    return (int)pos;
}

int sp_curves_encode_params_json(const SpCurvesModel *m, char *out, size_t cap)
{
    static const char *const kNames[3] = {"red", "green", "blue"};
    char abuf[256];
    size_t pos = 0;
    int n, i;
    if (!m || !out || cap < 32u) return -1;
    n = fmt_curve_array(&m->ch[0], abuf, sizeof(abuf));
    if (n < 0) return -1;
    n = snprintf(out, cap, "{\"points\":%s", abuf);
    if (n <= 0 || (size_t)n >= cap) return -1;
    pos = (size_t)n;
    for (i = 0; i < 3; ++i) {
        if (!sp_curves_channel_is_identity(&m->ch[i + 1])) {
            int al = fmt_curve_array(&m->ch[i + 1], abuf, sizeof(abuf));
            if (al < 0) return -1;
            n = snprintf(out + pos, cap - pos, ",\"%s\":%s", kNames[i], abuf);
            if (n <= 0 || (size_t)n >= cap - pos) return -1;
            pos += (size_t)n;
        }
    }
    if (pos + 2u > cap) return -1;
    out[pos++] = '}';
    out[pos] = '\0';
    return (int)pos;
}

int sp_curves_encode_exec_json(const SpCurvesModel *m, char *out, size_t cap)
{
    char pbuf[1024];
    int plen, n;
    if (!m || !out || cap < 64u) return -1;
    plen = sp_curves_encode_params_json(m, pbuf, sizeof(pbuf));
    if (plen < 0) return -1;
    n = snprintf(out, cap, "{\"cmd\":\"image.adjustments.curves\",\"params\":%s}", pbuf);
    return (n > 0 && (size_t)n < cap) ? n : -1;
}

int sp_curves_encode_preview_json(const SpCurvesModel *m, char *out, size_t cap)
{
    char pbuf[1024];
    int plen, n;
    if (!m || !out || cap < 96u) return -1;
    plen = sp_curves_encode_params_json(m, pbuf, sizeof(pbuf));
    if (plen < 0) return -1;
    n = snprintf(out, cap,
                 "{\"cmd\":\"preview.set\",\"params\":{\"cmd\":\"image.adjustments.curves\",\"params\":%s}}",
                 pbuf);
    return (n > 0 && (size_t)n < cap) ? n : -1;
}

/* --- Classic Mac OS 9 QuickDraw Curves movable-modal dialog (290 x 304) --- */

#if !defined(SP_HOST_TEST)
#include "LabKit.h"
#include "LabSave.h"
#include "Platinum.h"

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
    kCvModalClass = 4u,
    kCvPopupTag   = 'mhan',
    kCvDefaultTag = 'dflt',
    kCvW          = 290,
    kCvH          = 304,
    kCvGridX      = 49,
    kCvGridY      = 60,
    kCvGridS      = SP_CURVES_GRID_PX /* 192 */
};

typedef struct {
    WindowPtr win;
    SpCurvesModel *model;
    const SpCurvesCallbacks *cb;
    MenuHandle    ch_menu;
    ControlHandle ch_popup;
    ControlHandle chk_preview;
    ControlHandle btn_reset;
    ControlHandle btn_cancel;
    ControlHandle btn_ok;
    int dirty_preview;
    ULONGINT dirty_ticks;
    int preview_sent;
} SpCurvesUi;

static SpCurvesUi *s_live_cv = NULL;

void sp_curves_supply_histogram_mac(const SpLevelsHistogram *h)
{
    Rect r;
    if (!s_live_cv || !h || !h->valid) return;
    s_live_cv->model->hist = *h;
    if (s_live_cv->win) {
        GrafPtr saved;
        GetPort(&saved);
        SetPort(s_live_cv->win);
        SetRect(&r, kCvGridX, kCvGridY, kCvGridX + kCvGridS, kCvGridY + kCvGridS);
        InvalRect(&r);
        SetPort(saved);
    }
}

static void cv_paint_grid(SpCurvesUi *ui)
{
    const SpCurvesChannel *c = &ui->model->ch[ui->model->active_channel];
    uint8_t lut[256];
    unsigned long curve_col = 0x111111u;
    Rect gr, pr;
    int i, gx, gy;

    if (ui->model->active_channel == 1) curve_col = 0xCC2222u;
    else if (ui->model->active_channel == 2) curve_col = 0x228833u;
    else if (ui->model->active_channel == 3) curve_col = 0x2244CCu;

    boxFill(kCvGridX, kCvGridY, kCvGridS, kCvGridS, paper);

    /* Subtle background histogram bars inside curve grid. */
    if (ui->model->hist.valid) {
        const uint64_t *bins = ui->model->hist.luma;
        uint64_t max_bin = 1u;
        if (ui->model->active_channel == 1) bins = ui->model->hist.r;
        else if (ui->model->active_channel == 2) bins = ui->model->hist.g;
        else if (ui->model->active_channel == 3) bins = ui->model->hist.b;
        for (i = 0; i < 256; ++i) {
            if (bins[i] > max_bin) max_bin = bins[i];
        }
        color(0xDDDDDDu);
        for (i = 0; i < kCvGridS; ++i) {
            int bi = (i * 255) / (kCvGridS - 1);
            int bh = (int)((bins[bi] * (uint64_t)(kCvGridS - 8)) / max_bin);
            if (bh > 0) {
                MoveTo((short)(kCvGridX + i), (short)(kCvGridY + kCvGridS - 1));
                LineTo((short)(kCvGridX + i), (short)(kCvGridY + kCvGridS - 1 - bh));
            }
        }
    }

    /* Quarter-gridlines (48px spacing). */
    color(0xCCCCCCu);
    for (i = 1; i < 4; ++i) {
        int off = (kCvGridS * i) / 4;
        MoveTo((short)(kCvGridX + off), (short)kCvGridY);
        LineTo((short)(kCvGridX + off), (short)(kCvGridY + kCvGridS));
        MoveTo((short)kCvGridX, (short)(kCvGridY + off));
        LineTo((short)(kCvGridX + kCvGridS), (short)(kCvGridY + off));
    }

    /* Identity diagonal reference line. */
    color(0xAAAAAAu);
    MoveTo((short)kCvGridX, (short)(kCvGridY + kCvGridS));
    LineTo((short)(kCvGridX + kCvGridS), (short)kCvGridY);

    /* Smooth Fritsch-Carlson spline preview. */
    sp_curves_build_lut(c, lut);
    color(curve_col);
    PenSize(1, 1);
    gx = kCvGridX;
    gy = kCvGridY + kCvGridS - (lut[0] * kCvGridS) / 255;
    MoveTo((short)gx, (short)gy);
    for (i = 1; i <= kCvGridS; ++i) {
        int bi = (i * 255) / kCvGridS;
        gx = kCvGridX + i;
        gy = kCvGridY + kCvGridS - (lut[bi] * kCvGridS) / 255;
        LineTo((short)gx, (short)gy);
    }

    /* Control point handles (5x5 squares; selected filled black). */
    for (i = 0; i < (int)c->count; ++i) {
        int px = kCvGridX + (c->pts[i].x * kCvGridS) / 255;
        int py = kCvGridY + kCvGridS - (c->pts[i].y * kCvGridS) / 255;
        SetRect(&pr, (short)(px - 3), (short)(py - 3), (short)(px + 3), (short)(py + 3));
        if (i == ui->model->selected_pt) {
            ForeColor(blackColor);
            PaintRect(&pr);
        } else {
            ForeColor(whiteColor);
            PaintRect(&pr);
            ForeColor(blackColor);
            FrameRect(&pr);
        }
    }

    ForeColor(blackColor);
    BackColor(whiteColor);
    SetRect(&gr, kCvGridX - 1, kCvGridY - 1, kCvGridX + kCvGridS + 1, kCvGridY + kCvGridS + 1);
    FrameRect(&gr);
}

static void cv_paint_readout(SpCurvesUi *ui)
{
    unsigned long bg = LabSurface();
    unsigned long fg = LabText();
    const SpCurvesChannel *c = &ui->model->ch[ui->model->active_channel];
    char xb[24], yb[24], buf[64];
    int idx = ui->model->selected_pt;
    if (idx < 0 || (uint32_t)idx >= c->count) idx = 0;
    boxFill(192, 36, 90, 18, bg);
    sp_fmt_u64(xb, (uint64_t)c->pts[idx].x);
    sp_fmt_u64(yb, (uint64_t)c->pts[idx].y);
    snprintf(buf, sizeof(buf), "In %s Out %s", xb, yb);
    font(9, normal, fg);
    label(194, 48, buf);
    ForeColor(blackColor);
    BackColor(whiteColor);
}

static void cv_paint(SpCurvesUi *ui)
{
    unsigned long bg = LabSurface();
    unsigned long fg = LabText();
    boxFill(0, 0, kCvW, kCvH, bg);
    font(11, bold, fg);
    label(14, 21, "Curves");
    boxFill(10, 29, kCvW - 20, 1, shade);
    font(9, normal, fg);
    label(14, 48, "Channel:");
    cv_paint_readout(ui);
    cv_paint_grid(ui);
    boxFill(10, 260, kCvW - 20, 1, shade);
    {
        RGBColor saved_bg;
        theme_bg_push(&saved_bg);
        DrawControls(ui->win);
        theme_bg_pop(&saved_bg);
    }
}

static void cv_flush_preview(SpCurvesUi *ui)
{
    char pjson[1152];
    int len;
    if (!ui->cb) return;
    if (!ui->model->preview_enabled) {
        if (ui->preview_sent && ui->cb->on_preview_clear) {
            ui->cb->on_preview_clear(ui->cb->user);
            ui->preview_sent = 0;
        }
        ui->dirty_preview = 0;
        return;
    }
    if (!ui->cb->on_preview_set) { ui->dirty_preview = 0; return; }
    len = sp_curves_encode_preview_json(ui->model, pjson, sizeof(pjson));
    if (len > 0) {
        ui->cb->on_preview_set(ui->cb->user, pjson, (uint32_t)len);
        ui->preview_sent = 1;
    }
    ui->dirty_preview = 0;
}

int sp_curves_run_modal(SpCurvesModel *m, SpAppState *st,
                        const SpCurvesCallbacks *cb)
{
    SpCurvesUi ui;
    Rect screen, r, win_b;
    Str255 t;
    Boolean is_def = true;
    GrafPtr saved_port;
    EventRecord ev;
    int done = 0, accepted = 0;

    if (!m || !st) return 0;
    memset(&ui, 0, sizeof(ui));
    ui.model = m;
    ui.cb = cb;

    screen = qd.screenBits.bounds;
    SetRect(&r,
            (short)((screen.right - kCvW) / 2),
            (short)((screen.bottom - kCvH + 24) / 2),
            (short)((screen.right + kCvW) / 2),
            (short)((screen.bottom + kCvH + 24) / 2));
    if (r.top < 42) OffsetRect(&r, 0, (short)(42 - r.top));

    GetPort(&saved_port);
    sp_state_modal_enter(st);
    if (CreateNewWindow(kCvModalClass, 0u, &r, &ui.win) != 0 || !ui.win) {
        sp_state_modal_exit(st);
        SetPort(saved_port);
        return 0;
    }
    LabPString(t, "Curves");
    SetWTitle(ui.win, t);
    (void)SetThemeWindowBackground(ui.win, 1, true); /* kThemeBrushDialogBackgroundActive */
    SetPort(ui.win);
    SetRect(&win_b, 0, 0, kCvW, kCvH);

    ui.ch_menu = NewMenu(941, (ConstStr255Param)"\000");
    if (ui.ch_menu) {
        LabPString(t, "RGB");   AppendMenu(ui.ch_menu, t);
        LabPString(t, "Red");   AppendMenu(ui.ch_menu, t);
        LabPString(t, "Green"); AppendMenu(ui.ch_menu, t);
        LabPString(t, "Blue");  AppendMenu(ui.ch_menu, t);
        InsertMenu(ui.ch_menu, -1);
    }
    SetRect(&r, 70, 34, 180, 54);
    ui.ch_popup = NewControl(ui.win, &r, (ConstStr255Param)"\000", true, 0, 941, 0, SP_CTRL_POPUP_BUTTON, 1);
    if (ui.ch_popup && ui.ch_menu) {
        (void)SetControlData(ui.ch_popup, 0, kCvPopupTag, sizeof(MenuHandle), &ui.ch_menu);
        SetControlMaximum(ui.ch_popup, 4);
        SetControlValue(ui.ch_popup, 1);
    }

    LabPString(t, "Preview");
    SetRect(&r, 12, 271, 82, 291);
    ui.chk_preview = NewControl(ui.win, &r, t, true, (short)(m->preview_enabled ? 1 : 0), 0, 1, SP_CTRL_CHECK_BOX, 10);
    LabPString(t, "Reset");
    SetRect(&r, 90, 270, 144, 292);
    ui.btn_reset = NewControl(ui.win, &r, t, true, 0, 0, 1, SP_CTRL_PUSH_BUTTON, 11);
    LabPString(t, "Cancel");
    SetRect(&r, 152, 270, 212, 292);
    ui.btn_cancel = NewControl(ui.win, &r, t, true, 0, 0, 1, SP_CTRL_PUSH_BUTTON, 12);
    LabPString(t, "OK");
    SetRect(&r, 220, 270, 276, 292);
    ui.btn_ok = NewControl(ui.win, &r, t, true, 0, 0, 1, SP_CTRL_PUSH_BUTTON, 13);
    if (ui.btn_ok) {
        (void)SetControlData(ui.btn_ok, 0, kCvDefaultTag, sizeof(Boolean), &is_def);
    }

    ShowWindow(ui.win);
    SelectWindow(ui.win);
    s_live_cv = &ui;

    if (cb && cb->on_request_histogram) cb->on_request_histogram(cb->user);

    while (!done) {
        unsigned delay = 4u;
        if (ui.dirty_preview && (uint32_t)(TickCount() - ui.dirty_ticks) >= 6u) {
            cv_flush_preview(&ui);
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
                cv_paint(&ui);
                EndUpdate(ui.win);
            } else if (uw && cb && cb->on_update) {
                cb->on_update(cb->user, uw);
            }
        } else if (ev.what == keyDown || ev.what == autoKey) {
            int ch = ev.message & 0xFF;
            if (ch == 13 || ch == 3) { accepted = 1; done = 1; }
            else if (ch == 27 || ((ev.modifiers & cmdKey) && ch == '.')) { accepted = 0; done = 1; }
            else if (ch == 8 || ch == 127) {
                SpCurvesChannel *cc = &m->ch[m->active_channel];
                if (sp_curves_delete_point(cc, m->selected_pt)) {
                    m->selected_pt = 0;
                    SetPort(ui.win);
                    cv_paint_grid(&ui);
                    cv_paint_readout(&ui);
                    ui.dirty_preview = 1;
                    ui.dirty_ticks = TickCount();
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
                        int ch_idx = (int)GetControlValue(ctrl) - 1;
                        if (ch_idx < 0) ch_idx = 0;
                        if (ch_idx > 3) ch_idx = 3;
                        m->active_channel = ch_idx;
                        m->selected_pt = 0;
                        InvalRect(&win_b);
                    } else if (ref == 10 && cpart) {
                        m->preview_enabled = !m->preview_enabled;
                        theme_bg_push(&saved_bg);
                        SetControlValue(ctrl, (short)(m->preview_enabled ? 1 : 0));
                        theme_bg_pop(&saved_bg);
                        cv_flush_preview(&ui);
                    } else if (ref == 11 && cpart) {
                        sp_curves_reset_channel(m, m->active_channel);
                        cv_paint_grid(&ui);
                        cv_paint_readout(&ui);
                        ui.dirty_preview = 1;
                        ui.dirty_ticks = TickCount();
                    } else if (ref == 12 && cpart) {
                        accepted = 0; done = 1;
                    } else if (ref == 13 && cpart) {
                        accepted = 1; done = 1;
                    }
                } else if (local.h >= kCvGridX - 4 && local.h <= kCvGridX + kCvGridS + 4 &&
                           local.v >= kCvGridY - 4 && local.v <= kCvGridY + kCvGridS + 4) {
                    SpCurvesChannel *cc = &m->ch[m->active_channel];
                    int pt_idx = sp_curves_hit_point(cc, kCvGridX, kCvGridY, kCvGridS,
                                                     local.h, local.v, 6);
                    int deleted = 0;
                    if (pt_idx < 0) {
                        int cx = ((local.h - kCvGridX) * 255) / kCvGridS;
                        int cy = ((kCvGridY + kCvGridS - local.v) * 255) / kCvGridS;
                        pt_idx = sp_curves_add_point(cc, cx, cy);
                    }
                    if (pt_idx >= 0) {
                        m->selected_pt = pt_idx;
                        cv_paint_grid(&ui);
                        cv_paint_readout(&ui);
                        while (StillDown()) {
                            Point cur;
                            int out_far;
                            GetMouse(&cur);
                            out_far = (cur.h < kCvGridX - 20 || cur.h > kCvGridX + kCvGridS + 20 ||
                                       cur.v < kCvGridY - 20 || cur.v > kCvGridY + kCvGridS + 20);
                            if (out_far && pt_idx > 0 && (uint32_t)pt_idx < cc->count - 1u) {
                                if (sp_curves_delete_point(cc, pt_idx)) {
                                    deleted = 1;
                                    m->selected_pt = 0;
                                    cv_paint_grid(&ui);
                                    cv_paint_readout(&ui);
                                    break;
                                }
                            } else {
                                int nx = ((cur.h - kCvGridX) * 255) / kCvGridS;
                                int ny = ((kCvGridY + kCvGridS - cur.v) * 255) / kCvGridS;
                                if (nx != cc->pts[pt_idx].x || ny != cc->pts[pt_idx].y) {
                                    (void)sp_curves_move_point(cc, pt_idx, nx, ny);
                                    cv_paint_grid(&ui);
                                    cv_paint_readout(&ui);
                                }
                            }
                        }
                        (void)deleted;
                        ui.dirty_preview = 1;
                        ui.dirty_ticks = TickCount();
                    }
                }
            }
        }
    }

    s_live_cv = NULL;
    /* Only clear preview on Cancel/close; OK commits via record_edit which clears preview. */
    if (!accepted && ui.preview_sent && cb && cb->on_preview_clear) {
        cb->on_preview_clear(cb->user);
    }
    KillControls(ui.win);
    if (ui.ch_menu) { DeleteMenu(941); DisposeMenu(ui.ch_menu); }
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
