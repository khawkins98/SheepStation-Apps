#include "sp_huesat.h"
#include "sp_dialog.h"

#include <stdio.h>
#include <string.h>

static const char *const kHsLabels[SP_HUESAT_CHANNEL_COUNT] = {
    "Master", "Reds", "Yellows", "Greens", "Cyans", "Blues", "Magentas"
};

static const char *const kHsKeys[SP_HUESAT_CHANNEL_COUNT] = {
    "", "reds", "yellows", "greens", "cyans", "blues", "magentas"
};

/* Nominal center hue in degrees for each of the 6 non-master bands (matches Photoshop). */
static const float kHsBandCenter[SP_HUESAT_CHANNEL_COUNT] = {
    0.0f, 0.0f, 60.0f, 120.0f, 180.0f, 240.0f, 300.0f
};

const char *sp_huesat_channel_label(int ch)
{
    if (ch < 0 || ch >= SP_HUESAT_CHANNEL_COUNT) return kHsLabels[0];
    return kHsLabels[ch];
}

const char *sp_huesat_channel_key(int ch)
{
    if (ch < 0 || ch >= SP_HUESAT_CHANNEL_COUNT) return "";
    return kHsKeys[ch];
}

void sp_huesat_init(SpHueSatModel *m)
{
    if (!m) return;
    memset(m, 0, sizeof(*m));
    m->active_channel = 0;
    m->colorize = 0;
    m->preview_enabled = 1;
}

void sp_huesat_reset_channel(SpHueSatModel *m, int ch)
{
    if (!m || ch < 0 || ch >= SP_HUESAT_CHANNEL_COUNT) return;
    m->ranges[ch].hue = 0;
    m->ranges[ch].saturation = 0;
    m->ranges[ch].lightness = 0;
}

void sp_huesat_reset_all(SpHueSatModel *m)
{
    int i;
    if (!m) return;
    for (i = 0; i < SP_HUESAT_CHANNEL_COUNT; ++i) {
        sp_huesat_reset_channel(m, i);
    }
    m->colorize = 0;
}

void sp_huesat_clamp_range(SpHueSatRange *r)
{
    if (!r) return;
    if (r->hue < -180) r->hue = -180;
    if (r->hue > 180)  r->hue = 180;
    if (r->saturation < -100) r->saturation = -100;
    if (r->saturation > 100)  r->saturation = 100;
    if (r->lightness < -100)  r->lightness = -100;
    if (r->lightness > 100)   r->lightness = 100;
}

int sp_huesat_range_is_default(const SpHueSatRange *r)
{
    if (!r) return 1;
    return (r->hue == 0 && r->saturation == 0 && r->lightness == 0);
}

void sp_huesat_set_colorize(SpHueSatModel *m, int enabled)
{
    if (!m) return;
    m->colorize = enabled ? 1 : 0;
    if (m->colorize) {
        m->active_channel = 0;
        if (m->ranges[0].saturation < 0) {
            m->ranges[0].saturation = 0;
        }
    }
}

static float clamp01(float v)
{
    if (v < 0.0f) return 0.0f;
    if (v > 1.0f) return 1.0f;
    return v;
}

static float wrap360(float deg)
{
    while (deg < 0.0f) deg += 360.0f;
    while (deg >= 360.0f) deg -= 360.0f;
    return deg;
}

static float absf_local(float v)
{
    return (v < 0.0f) ? -v : v;
}

/* Pure-C11 zero-libm HSL -> RGB (h_deg in degrees, s/l in 0..1, outputs 0..255). */
void sp_huesat_hsl_to_rgb(float h_deg, float s, float l, uint8_t rgb[3])
{
    float h, c, hp, x, m, r1 = 0.0f, g1 = 0.0f, b1 = 0.0f;
    int ri, gi, bi;
    if (!rgb) return;
    h = wrap360(h_deg);
    s = clamp01(s);
    l = clamp01(l);
    c = (1.0f - absf_local(2.0f * l - 1.0f)) * s;
    hp = h / 60.0f;
    {
        float mod2 = hp;
        while (mod2 >= 2.0f) mod2 -= 2.0f;
        x = c * (1.0f - absf_local(mod2 - 1.0f));
    }
    if (hp < 1.0f)      { r1 = c; g1 = x; b1 = 0.0f; }
    else if (hp < 2.0f) { r1 = x; g1 = c; b1 = 0.0f; }
    else if (hp < 3.0f) { r1 = 0.0f; g1 = c; b1 = x; }
    else if (hp < 4.0f) { r1 = 0.0f; g1 = x; b1 = c; }
    else if (hp < 5.0f) { r1 = x; g1 = 0.0f; b1 = c; }
    else                { r1 = c; g1 = 0.0f; b1 = x; }
    m = l - c * 0.5f;
    ri = (int)((r1 + m) * 255.0f + 0.5f);
    gi = (int)((g1 + m) * 255.0f + 0.5f);
    bi = (int)((b1 + m) * 255.0f + 0.5f);
    if (ri < 0) ri = 0; else if (ri > 255) ri = 255;
    if (gi < 0) gi = 0; else if (gi > 255) gi = 255;
    if (bi < 0) bi = 0; else if (bi > 255) bi = 255;
    rgb[0] = (uint8_t)ri;
    rgb[1] = (uint8_t)gi;
    rgb[2] = (uint8_t)bi;
}

static float hue_band_weight(float base_h, float center_h)
{
    /* Classic 30-deg core / 30-deg feather triangular falloff around each 60-deg band. */
    float d = absf_local(base_h - center_h);
    if (d > 180.0f) d = 360.0f - d;
    if (d <= 15.0f) return 1.0f;
    if (d >= 45.0f) return 0.0f;
    return (45.0f - d) / 30.0f;
}

void sp_huesat_eval_ramp_rgb(const SpHueSatModel *m, int is_output,
                             int pos, int width, uint8_t rgb[3])
{
    float base_h;
    if (!rgb) return;
    if (width <= 1) width = 2;
    if (pos < 0) pos = 0;
    if (pos >= width) pos = width - 1;
    base_h = ((float)pos * 360.0f) / (float)(width - 1);

    if (!is_output || !m) {
        sp_huesat_hsl_to_rgb(base_h, 1.0f, 0.5f, rgb);
        return;
    }

    if (m->colorize) {
        float th = wrap360((float)m->ranges[0].hue);
        float ts = clamp01((float)(m->ranges[0].saturation < 0 ? 0 : m->ranges[0].saturation) / 100.0f);
        float tl = (float)m->ranges[0].lightness / 100.0f;
        float out_l = 0.5f;
        if (tl >= 0.0f) out_l = 0.5f + tl * 0.5f;
        else out_l = 0.5f * (1.0f + tl);
        sp_huesat_hsl_to_rgb(th, ts, clamp01(out_l), rgb);
        return;
    }

    {
        float dh = (float)m->ranges[0].hue;
        float ds = (float)m->ranges[0].saturation;
        float dl = (float)m->ranges[0].lightness;
        int b;
        for (b = 1; b < SP_HUESAT_CHANNEL_COUNT; ++b) {
            if (!sp_huesat_range_is_default(&m->ranges[b])) {
                float w = hue_band_weight(base_h, kHsBandCenter[b]);
                if (w > 0.0f) {
                    dh += (float)m->ranges[b].hue * w;
                    ds += (float)m->ranges[b].saturation * w;
                    dl += (float)m->ranges[b].lightness * w;
                }
            }
        }
        if (ds < -100.0f) ds = -100.0f; else if (ds > 100.0f) ds = 100.0f;
        if (dl < -100.0f) dl = -100.0f; else if (dl > 100.0f) dl = 100.0f;
        {
            float out_s = clamp01(1.0f + ds / 100.0f);
            float out_l = (dl >= 0.0f) ? (0.5f + (dl / 100.0f) * 0.5f)
                                       : (0.5f * (1.0f + dl / 100.0f));
            sp_huesat_hsl_to_rgb(wrap360(base_h + dh), out_s, clamp01(out_l), rgb);
        }
    }
}

/* --- Exact JSON encoding matching engine/src/adjust.rs (zero %f/%g/%llu) --- */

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

static int fmt_hs_fields(const SpHueSatRange *r, char *out, size_t cap)
{
    SpHueSatRange cc = *r;
    char hb[24], sb[24], lb[24];
    int n;
    sp_huesat_clamp_range(&cc);
    fmt_signed_i32(hb, cc.hue);
    fmt_signed_i32(sb, cc.saturation);
    fmt_signed_i32(lb, cc.lightness);
    n = snprintf(out, cap, "\"hue\":%s,\"saturation\":%s,\"lightness\":%s", hb, sb, lb);
    return (n > 0 && (size_t)n < cap) ? n : -1;
}

int sp_huesat_encode_params_json(const SpHueSatModel *m, char *out, size_t cap)
{
    SpHueSatRange master;
    char fbuf[128];
    size_t pos = 0;
    int n, i;

    if (!m || !out || cap < 80u) return -1;
    master = m->ranges[0];
    sp_huesat_clamp_range(&master);
    if (m->colorize && master.saturation < 0) master.saturation = 0;

    n = fmt_hs_fields(&master, fbuf, sizeof(fbuf));
    if (n < 0) return -1;
    n = snprintf(out, cap, "{%s,\"colorize\":%s", fbuf, m->colorize ? "true" : "false");
    if (n <= 0 || (size_t)n >= cap) return -1;
    pos = (size_t)n;

    for (i = 1; i < SP_HUESAT_CHANNEL_COUNT; ++i) {
        if (!sp_huesat_range_is_default(&m->ranges[i])) {
            int fl = fmt_hs_fields(&m->ranges[i], fbuf, sizeof(fbuf));
            if (fl < 0) return -1;
            n = snprintf(out + pos, cap - pos, ",\"%s\":{%s}", kHsKeys[i], fbuf);
            if (n <= 0 || (size_t)n >= cap - pos) return -1;
            pos += (size_t)n;
        }
    }
    if (pos + 2u > cap) return -1;
    out[pos++] = '}';
    out[pos] = '\0';
    return (int)pos;
}

int sp_huesat_encode_exec_json(const SpHueSatModel *m, char *out, size_t cap)
{
    char pbuf[640];
    int plen, n;
    if (!m || !out || cap < 96u) return -1;
    plen = sp_huesat_encode_params_json(m, pbuf, sizeof(pbuf));
    if (plen < 0) return -1;
    n = snprintf(out, cap, "{\"cmd\":\"image.adjustments.hueSaturation\",\"params\":%s}", pbuf);
    return (n > 0 && (size_t)n < cap) ? n : -1;
}

int sp_huesat_encode_preview_json(const SpHueSatModel *m, char *out, size_t cap)
{
    char pbuf[640];
    int plen, n;
    if (!m || !out || cap < 112u) return -1;
    plen = sp_huesat_encode_params_json(m, pbuf, sizeof(pbuf));
    if (plen < 0) return -1;
    n = snprintf(out, cap,
                 "{\"cmd\":\"preview.set\",\"params\":{\"cmd\":\"image.adjustments.hueSaturation\",\"params\":%s}}",
                 pbuf);
    return (n > 0 && (size_t)n < cap) ? n : -1;
}

/* --- Classic Mac OS 9 QuickDraw Hue/Saturation modal dialog (340 x 308) --- */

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
    kHsModalClass = 4u,
    kHsPopupTag   = 'mhan',
    kHsDefaultTag = 'dflt',
    kHsMenuId     = 980,
    kHsRampX      = 42,
    kHsRampW      = 256,
    kHsRampInY    = 198,
    kHsRampOutY   = 236,
    kHsRampH      = 22
};

typedef struct {
    WindowPtr win;
    SpHueSatModel *model;
    const SpHueSatCallbacks *cb;
    MenuHandle    ch_menu;
    ControlHandle ch_popup;
    ControlHandle sl_hue;
    ControlHandle sl_sat;
    ControlHandle sl_light;
    ControlHandle chk_colorize;
    ControlHandle chk_preview;
    ControlHandle btn_reset;
    ControlHandle btn_cancel;
    ControlHandle btn_ok;
    int dirty_preview;
    ULONGINT dirty_ticks;
    int preview_sent;
} SpHueSatUi;

static SpHueSatUi *s_live_hs = NULL;

static void hs_sync_controls(SpHueSatUi *ui)
{
    GrafPtr saved_port;
    RGBColor saved_bg;
    int ch = ui->model->active_channel;
    const SpHueSatRange *r;
    if (!ui->win) return;
    if (ch < 0 || ch >= SP_HUESAT_CHANNEL_COUNT) ch = 0;
    r = &ui->model->ranges[ch];
    GetPort(&saved_port);
    SetPort(ui->win);
    theme_bg_push(&saved_bg);
    if (ui->ch_popup) {
        SetControlValue(ui->ch_popup, (short)(ch + 1));
        HiliteControl(ui->ch_popup, (short)(ui->model->colorize ? 255 : 0));
    }
    if (ui->sl_hue)   SetControlValue(ui->sl_hue,   (short)(r->hue + 180));
    if (ui->sl_sat) {
        SetControlMinimum(ui->sl_sat, (short)(ui->model->colorize ? 100 : 0));
        SetControlValue(ui->sl_sat, (short)(r->saturation + 100));
    }
    if (ui->sl_light) SetControlValue(ui->sl_light, (short)(r->lightness + 100));
    if (ui->chk_colorize) SetControlValue(ui->chk_colorize, (short)(ui->model->colorize ? 1 : 0));
    if (ui->chk_preview)  SetControlValue(ui->chk_preview,  (short)(ui->model->preview_enabled ? 1 : 0));
    theme_bg_pop(&saved_bg);
    SetPort(saved_port);
}

static void hs_read_slider(SpHueSatUi *ui, ControlHandle ctrl)
{
    SpHueSatRange *r = &ui->model->ranges[ui->model->active_channel];
    long ref = GetControlReference(ctrl);
    int val = (int)GetControlValue(ctrl);
    if (ref == 2)      r->hue = val - 180;
    else if (ref == 3) {
        r->saturation = val - 100;
        if (ui->model->colorize && r->saturation < 0) r->saturation = 0;
    } else if (ref == 4) {
        r->lightness = val - 100;
    }
    sp_huesat_clamp_range(r);
}

static void hs_paint_ramp(int y, const SpHueSatModel *m, int is_output)
{
    int x;
    Rect fr;
    for (x = 0; x < kHsRampW; ++x) {
        uint8_t rgb[3];
        unsigned long col;
        sp_huesat_eval_ramp_rgb(m, is_output, x, kHsRampW, rgb);
        col = ((unsigned long)rgb[0] << 16) |
              ((unsigned long)rgb[1] << 8) |
              (unsigned long)rgb[2];
        color(col);
        MoveTo((short)(kHsRampX + x), (short)y);
        LineTo((short)(kHsRampX + x), (short)(y + kHsRampH - 1));
    }
    ForeColor(blackColor);
    BackColor(whiteColor);
    SetRect(&fr, kHsRampX - 1, y - 1, kHsRampX + kHsRampW + 1, y + kHsRampH + 1);
    FrameRect(&fr);
}

static void hs_paint_dynamic(SpHueSatUi *ui)
{
    unsigned long bg = LabSurface();
    unsigned long fg = LabText();
    const SpHueSatRange *r = &ui->model->ranges[ui->model->active_channel];
    char buf[24];

    boxFill(278, 60, 54, 96, bg);
    font(9, normal, fg);
    fmt_signed_i32(buf, r->hue);
    label(284, 78, buf);
    fmt_signed_i32(buf, r->saturation);
    label(284, 110, buf);
    fmt_signed_i32(buf, r->lightness);
    label(284, 142, buf);

    hs_paint_ramp(kHsRampInY, ui->model, 0);
    hs_paint_ramp(kHsRampOutY, ui->model, 1);
    ForeColor(blackColor);
    BackColor(whiteColor);
}

static void hs_paint(SpHueSatUi *ui)
{
    unsigned long bg = LabSurface();
    unsigned long fg = LabText();
    boxFill(0, 0, SP_HUESAT_DLG_W, SP_HUESAT_DLG_H, bg);
    font(11, bold, fg);
    label(14, 21, "Hue/Saturation");
    boxFill(10, 29, SP_HUESAT_DLG_W - 20, 1, shade);
    font(9, normal, fg);
    label(14, 48, "Edit:");
    label(14, 78, "Hue");
    label(14, 110, "Saturation");
    label(14, 142, "Lightness");
    label(14, 212, "In");
    label(14, 250, "Out");
    hs_paint_dynamic(ui);
    boxFill(10, 268, SP_HUESAT_DLG_W - 20, 1, shade);
    {
        RGBColor saved_bg;
        theme_bg_push(&saved_bg);
        DrawControls(ui->win);
        theme_bg_pop(&saved_bg);
    }
}

static pascal void hs_slider_action(ControlHandle ctrl, short part)
{
    SpHueSatUi *ui = s_live_hs;
    (void)part;
    if (!ui || !ctrl) return;
    hs_read_slider(ui, ctrl);
    SetPort(ui->win);
    hs_paint_dynamic(ui);
    theme_bg_apply();
    ui->dirty_preview = 1;
    ui->dirty_ticks = TickCount();
}

static void hs_flush_preview(SpHueSatUi *ui)
{
    char pjson[768];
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
    len = sp_huesat_encode_preview_json(ui->model, pjson, sizeof(pjson));
    if (len > 0) {
        ui->cb->on_preview_set(ui->cb->user, pjson, (uint32_t)len);
        ui->preview_sent = 1;
    }
    ui->dirty_preview = 0;
}

int sp_huesat_run_modal(SpHueSatModel *m, SpAppState *st,
                        const SpHueSatCallbacks *cb)
{
    SpHueSatUi ui;
    Rect screen, r, win_b;
    Str255 t;
    Boolean is_def = true;
    GrafPtr saved_port;
    ControlActionUPP sl_upp;
    EventRecord ev;
    int i, done = 0, accepted = 0;

    if (!m || !st) return 0;
    memset(&ui, 0, sizeof(ui));
    ui.model = m;
    ui.cb = cb;

    screen = qd.screenBits.bounds;
    SetRect(&r,
            (short)((screen.right - SP_HUESAT_DLG_W) / 2),
            (short)((screen.bottom - SP_HUESAT_DLG_H + 24) / 2),
            (short)((screen.right + SP_HUESAT_DLG_W) / 2),
            (short)((screen.bottom + SP_HUESAT_DLG_H + 24) / 2));
    if (r.top < 42) OffsetRect(&r, 0, (short)(42 - r.top));

    GetPort(&saved_port);
    sp_state_modal_enter(st);
    if (CreateNewWindow(kHsModalClass, 0u, &r, &ui.win) != 0 || !ui.win) {
        sp_state_modal_exit(st);
        SetPort(saved_port);
        return 0;
    }
    LabPString(t, "Hue/Saturation");
    SetWTitle(ui.win, t);
    (void)SetThemeWindowBackground(ui.win, 1, true);
    SetPort(ui.win);
    SetRect(&win_b, 0, 0, SP_HUESAT_DLG_W, SP_HUESAT_DLG_H);

    ui.ch_menu = NewMenu(kHsMenuId, (ConstStr255Param)"\000");
    if (ui.ch_menu) {
        for (i = 0; i < SP_HUESAT_CHANNEL_COUNT; ++i) {
            LabPString(t, kHsLabels[i]);
            AppendMenu(ui.ch_menu, t);
        }
        InsertMenu(ui.ch_menu, -1);
    }
    SetRect(&r, 60, 34, 176, 54);
    ui.ch_popup = NewControl(ui.win, &r, (ConstStr255Param)"\000", true,
                             0, kHsMenuId, 0, SP_CTRL_POPUP_BUTTON, 1);
    if (ui.ch_popup && ui.ch_menu) {
        (void)SetControlData(ui.ch_popup, 0, kHsPopupTag, sizeof(MenuHandle), &ui.ch_menu);
        SetControlMaximum(ui.ch_popup, SP_HUESAT_CHANNEL_COUNT);
        SetControlValue(ui.ch_popup, 1);
    }

    SetRect(&r, 82, 64, 272, 82);
    ui.sl_hue = NewControl(ui.win, &r, (ConstStr255Param)"\000", true, 180, 0, 360, SP_CTRL_SLIDER, 2);
    SetRect(&r, 82, 96, 272, 114);
    ui.sl_sat = NewControl(ui.win, &r, (ConstStr255Param)"\000", true, 100, 0, 200, SP_CTRL_SLIDER, 3);
    SetRect(&r, 82, 128, 272, 146);
    ui.sl_light = NewControl(ui.win, &r, (ConstStr255Param)"\000", true, 100, 0, 200, SP_CTRL_SLIDER, 4);

    LabPString(t, "Colorize");
    SetRect(&r, 14, 158, 120, 178);
    ui.chk_colorize = NewControl(ui.win, &r, t, true, (short)(m->colorize ? 1 : 0), 0, 1, SP_CTRL_CHECK_BOX, 5);

    LabPString(t, "Preview");
    SetRect(&r, 14, 278, 86, 298);
    ui.chk_preview = NewControl(ui.win, &r, t, true, (short)(m->preview_enabled ? 1 : 0), 0, 1, SP_CTRL_CHECK_BOX, 10);
    LabPString(t, "Reset");
    SetRect(&r, 120, 276, 176, 298);
    ui.btn_reset = NewControl(ui.win, &r, t, true, 0, 0, 1, SP_CTRL_PUSH_BUTTON, 11);
    LabPString(t, "Cancel");
    SetRect(&r, 190, 276, 254, 298);
    ui.btn_cancel = NewControl(ui.win, &r, t, true, 0, 0, 1, SP_CTRL_PUSH_BUTTON, 12);
    LabPString(t, "OK");
    SetRect(&r, 264, 276, 326, 298);
    ui.btn_ok = NewControl(ui.win, &r, t, true, 0, 0, 1, SP_CTRL_PUSH_BUTTON, 13);
    if (ui.btn_ok) {
        (void)SetControlData(ui.btn_ok, 0, kHsDefaultTag, sizeof(Boolean), &is_def);
    }

    hs_sync_controls(&ui);
    ShowWindow(ui.win);
    SelectWindow(ui.win);
    s_live_hs = &ui;
    sl_upp = NewControlActionUPP(hs_slider_action);

    while (!done) {
        unsigned delay = 4u;
        if (ui.dirty_preview && (uint32_t)(TickCount() - ui.dirty_ticks) >= 6u) {
            hs_flush_preview(&ui);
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
                hs_paint(&ui);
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
                SetPort(ui.win);
                GlobalToLocal(&local);
                if (FindControl(local, ui.win, &ctrl) && ctrl) {
                    long ref = GetControlReference(ctrl);
                    ControlActionUPP use_upp = (ref >= 2 && ref <= 4) ? sl_upp : NULL;
                    RGBColor saved_bg;
                    short cpart;
                    theme_bg_push(&saved_bg);
                    cpart = TrackControl(ctrl, local, use_upp);
                    theme_bg_pop(&saved_bg);
                    if (ref >= 2 && ref <= 4) {
                        hs_read_slider(&ui, ctrl);
                        hs_sync_controls(&ui);
                        hs_paint_dynamic(&ui);
                        ui.dirty_preview = 1;
                        ui.dirty_ticks = TickCount();
                    } else if (ref == 1 && cpart) {
                        int ch_idx = (int)GetControlValue(ctrl) - 1;
                        if (ch_idx < 0) ch_idx = 0;
                        if (ch_idx >= SP_HUESAT_CHANNEL_COUNT) ch_idx = SP_HUESAT_CHANNEL_COUNT - 1;
                        m->active_channel = ch_idx;
                        hs_sync_controls(&ui);
                        InvalRect(&win_b);
                    } else if (ref == 5 && cpart) {
                        sp_huesat_set_colorize(m, !m->colorize);
                        hs_sync_controls(&ui);
                        hs_paint_dynamic(&ui);
                        ui.dirty_preview = 1;
                        ui.dirty_ticks = TickCount();
                    } else if (ref == 10 && cpart) {
                        m->preview_enabled = !m->preview_enabled;
                        theme_bg_push(&saved_bg);
                        SetControlValue(ctrl, (short)(m->preview_enabled ? 1 : 0));
                        theme_bg_pop(&saved_bg);
                        hs_flush_preview(&ui);
                    } else if (ref == 11 && cpart) {
                        sp_huesat_reset_channel(m, m->active_channel);
                        hs_sync_controls(&ui);
                        hs_paint_dynamic(&ui);
                        ui.dirty_preview = 1;
                        ui.dirty_ticks = TickCount();
                    } else if (ref == 12 && cpart) {
                        accepted = 0; done = 1;
                    } else if (ref == 13 && cpart) {
                        accepted = 1; done = 1;
                    }
                }
            }
        }
    }

    s_live_hs = NULL;
    if (sl_upp) DisposeControlActionUPP(sl_upp);
    /* Only clear preview on Cancel/close; OK commits via record_edit which clears preview. */
    if (!accepted && ui.preview_sent && cb && cb->on_preview_clear) {
        cb->on_preview_clear(cb->user);
    }
    KillControls(ui.win);
    if (ui.ch_menu) { DeleteMenu(kHsMenuId); DisposeMenu(ui.ch_menu); }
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
