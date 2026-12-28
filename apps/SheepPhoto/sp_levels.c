#include "sp_levels.h"
#include "sp_dialog.h"

#include <stdio.h>
#include <string.h>

static void set_default_ch(SpLevelsChannel *c)
{
    c->in_black = 0;
    c->in_white = 255;
    c->gamma = 1.0f;
    c->out_black = 0;
    c->out_white = 255;
}

void sp_levels_init(SpLevelsModel *m)
{
    int i;
    if (!m) return;
    memset(m, 0, sizeof(*m));
    for (i = 0; i < 4; ++i) set_default_ch(&m->ch[i]);
    m->active_channel = 0;
    m->preview_enabled = 1;
}

void sp_levels_reset_channel(SpLevelsModel *m, int ch)
{
    if (!m || ch < 0 || ch > 3) return;
    set_default_ch(&m->ch[ch]);
}

void sp_levels_reset_all(SpLevelsModel *m)
{
    int i;
    if (!m) return;
    for (i = 0; i < 4; ++i) set_default_ch(&m->ch[i]);
}

void sp_levels_clamp_channel(SpLevelsChannel *c)
{
    if (!c) return;
    if (c->in_black < 0) c->in_black = 0;
    if (c->in_black > 253) c->in_black = 253;
    if (c->in_white < 2) c->in_white = 2;
    if (c->in_white > 255) c->in_white = 255;
    if (c->in_black >= c->in_white) {
        if (c->in_black >= 254) {
            c->in_black = 253;
            c->in_white = 255;
        } else {
            c->in_white = c->in_black + 2;
            if (c->in_white > 255) c->in_white = 255;
        }
    }
    if (!(c->gamma >= 0.10f)) c->gamma = 0.10f;
    if (c->gamma > 9.99f) c->gamma = 9.99f;
    if (c->out_black < 0) c->out_black = 0;
    if (c->out_black > 255) c->out_black = 255;
    if (c->out_white < 0) c->out_white = 0;
    if (c->out_white > 255) c->out_white = 255;
}

int sp_levels_channel_is_default(const SpLevelsChannel *c)
{
    if (!c) return 1;
    return (c->in_black == 0 && c->in_white == 255 &&
            c->out_black == 0 && c->out_white == 255 &&
            c->gamma >= 0.995f && c->gamma <= 1.005f);
}

/* --- Zero-heap histogram JSON parser --- */

typedef struct {
    const char *p;
    const char *end;
} HJson;

static void hjson_ws(HJson *c)
{
    while (c->p < c->end) {
        char ch = *c->p;
        if (ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n') c->p++;
        else break;
    }
}

static int hjson_expect(HJson *c, char ch)
{
    hjson_ws(c);
    if (c->p >= c->end || *c->p != ch) return 0;
    c->p++;
    return 1;
}

static int hjson_str(HJson *c, char *out, size_t cap)
{
    size_t n = 0;
    hjson_ws(c);
    if (c->p >= c->end || *c->p != '"') return 0;
    c->p++;
    while (c->p < c->end) {
        char ch = *c->p++;
        if (ch == '"') {
            if (out && cap > 0) out[(n < cap - 1u) ? n : (cap - 1u)] = '\0';
            return 1;
        }
        if (ch == '\\' && c->p < c->end) ch = *c->p++;
        if (out && cap > 1u && n < cap - 1u) out[n] = ch;
        n++;
    }
    return 0;
}

static int hjson_u64(HJson *c, uint64_t *out)
{
    uint64_t v = 0;
    int saw = 0;
    hjson_ws(c);
    while (c->p < c->end && *c->p >= '0' && *c->p <= '9') {
        uint64_t d = (uint64_t)(*c->p - '0');
        if (v > (UINT64_MAX - d) / 10u) return 0;
        v = v * 10u + d;
        saw = 1;
        c->p++;
    }
    if (!saw) return 0;
    if (out) *out = v;
    return 1;
}

static int hjson_bins(HJson *c, uint64_t bins[256])
{
    int i = 0;
    if (!hjson_expect(c, '[')) return 0;
    hjson_ws(c);
    if (c->p < c->end && *c->p == ']') { c->p++; return 1; }
    for (;;) {
        uint64_t v = 0;
        if (!hjson_u64(c, &v)) return 0;
        if (i < 256) bins[i] = v;
        i++;
        hjson_ws(c);
        if (c->p < c->end && *c->p == ',') { c->p++; continue; }
        return hjson_expect(c, ']') && (i == 256);
    }
}

static int hjson_skip(HJson *c, int depth)
{
    char ch;
    if (depth > 8) return 0;
    hjson_ws(c);
    if (c->p >= c->end) return 0;
    ch = *c->p;
    if (ch == '"') return hjson_str(c, NULL, 0);
    if (ch == '[') {
        c->p++;
        hjson_ws(c);
        if (c->p < c->end && *c->p == ']') { c->p++; return 1; }
        for (;;) {
            if (!hjson_skip(c, depth + 1)) return 0;
            hjson_ws(c);
            if (c->p < c->end && *c->p == ',') { c->p++; continue; }
            return hjson_expect(c, ']');
        }
    }
    if (ch == '{') {
        c->p++;
        hjson_ws(c);
        if (c->p < c->end && *c->p == '}') { c->p++; return 1; }
        for (;;) {
            if (!hjson_str(c, NULL, 0) || !hjson_expect(c, ':') || !hjson_skip(c, depth + 1)) return 0;
            hjson_ws(c);
            if (c->p < c->end && *c->p == ',') { c->p++; continue; }
            return hjson_expect(c, '}');
        }
    }
    if ((size_t)(c->end - c->p) >= 4 && memcmp(c->p, "true", 4) == 0) { c->p += 4; return 1; }
    if ((size_t)(c->end - c->p) >= 5 && memcmp(c->p, "false", 5) == 0) { c->p += 5; return 1; }
    if ((size_t)(c->end - c->p) >= 4 && memcmp(c->p, "null", 4) == 0) { c->p += 4; return 1; }
    if (ch == '-') c->p++;
    if (!hjson_u64(c, NULL)) return 0;
    if (c->p < c->end && *c->p == '.') { c->p++; while (c->p < c->end && *c->p >= '0' && *c->p <= '9') c->p++; }
    return 1;
}

int sp_levels_parse_histogram(const char *json, size_t len, SpLevelsHistogram *out)
{
    HJson c;
    char key[24];
    int saw_luma = 0;
    int saw_rgb = 0;
    if (!json || len == 0 || !out) return 0;
    memset(out, 0, sizeof(*out));
    c.p = json;
    c.end = json + len;
    if (!hjson_expect(&c, '{')) return 0;
    hjson_ws(&c);
    if (c.p < c.end && *c.p == '}') return 0;
    for (;;) {
        if (!hjson_str(&c, key, sizeof(key)) || !hjson_expect(&c, ':')) return 0;
        if (strcmp(key, "r") == 0) {
            if (!hjson_bins(&c, out->r)) return 0;
            saw_rgb |= 1;
        } else if (strcmp(key, "g") == 0) {
            if (!hjson_bins(&c, out->g)) return 0;
            saw_rgb |= 2;
        } else if (strcmp(key, "b") == 0) {
            if (!hjson_bins(&c, out->b)) return 0;
            saw_rgb |= 4;
        } else if (strcmp(key, "luma") == 0) {
            if (!hjson_bins(&c, out->luma)) return 0;
            saw_luma = 1;
        } else if (strcmp(key, "samples") == 0) {
            if (!hjson_u64(&c, &out->samples)) return 0;
        } else {
            if (!hjson_skip(&c, 1)) return 0;
        }
        hjson_ws(&c);
        if (c.p < c.end && *c.p == ',') { c.p++; continue; }
        if (!hjson_expect(&c, '}')) return 0;
        break;
    }
    if (out->samples == 0 && saw_luma) {
        int i;
        for (i = 0; i < 256; ++i) out->samples += out->luma[i];
    }
    out->valid = (saw_luma || saw_rgb == 7) ? 1 : 0;
    return out->valid;
}

void sp_levels_auto_channel(const uint64_t bins[256], uint64_t total_samples,
                            SpLevelsChannel *out)
{
    uint64_t sum = 0, clip, acc = 0;
    int i, lo = 0, hi = 255;
    if (!bins || !out) return;
    set_default_ch(out);
    if (total_samples == 0) {
        for (i = 0; i < 256; ++i) sum += bins[i];
        total_samples = sum;
    }
    if (total_samples == 0) return;

    /* 0.5% clip on both shadow and highlight tails. */
    clip = total_samples / 200u;
    if (clip == 0 && total_samples >= 2u) clip = 1u;

    for (i = 0; i < 256; ++i) {
        acc += bins[i];
        if (acc >= clip) { lo = i; break; }
    }
    acc = 0;
    for (i = 255; i >= 0; --i) {
        acc += bins[i];
        if (acc >= clip) { hi = i; break; }
    }
    if (lo > 253) lo = 253;
    if (hi < lo + 2) {
        hi = lo + 2;
        if (hi > 255) { hi = 255; lo = 253; }
    }
    out->in_black = lo;
    out->in_white = hi;
    out->gamma = 1.0f;
    out->out_black = 0;
    out->out_white = 255;
    sp_levels_clamp_channel(out);
}

void sp_levels_auto(SpLevelsModel *m)
{
    const uint64_t *bins;
    if (!m || !m->hist.valid) return;
    if (m->active_channel == 1) bins = m->hist.r;
    else if (m->active_channel == 2) bins = m->hist.g;
    else if (m->active_channel == 3) bins = m->hist.b;
    else bins = m->hist.luma;
    sp_levels_auto_channel(bins, m->hist.samples, &m->ch[m->active_channel]);
}

/* --- Exact JSON encoding matching engine/src/adjust.rs (zero %f/%llu) --- */

static int fmt_levels_fields(const SpLevelsChannel *c, char *out, size_t cap)
{
    char b0[24], b1[24], gbuf[24], o0[24], o1[24];
    int n;
    SpLevelsChannel cc = *c;
    sp_levels_clamp_channel(&cc);
    sp_fmt_u64(b0, (uint64_t)cc.in_black);
    sp_fmt_u64(b1, (uint64_t)cc.in_white);
    sp_fmt_fixed(gbuf, (double)cc.gamma, 2);
    sp_fmt_u64(o0, (uint64_t)cc.out_black);
    sp_fmt_u64(o1, (uint64_t)cc.out_white);
    n = snprintf(out, cap,
                 "\"inBlack\":%s,\"inWhite\":%s,\"gamma\":%s,\"outBlack\":%s,\"outWhite\":%s",
                 b0, b1, gbuf, o0, o1);
    return (n > 0 && (size_t)n < cap) ? n : -1;
}

int sp_levels_encode_params_json(const SpLevelsModel *m, char *out, size_t cap)
{
    static const char *const kNames[3] = {"red", "green", "blue"};
    char fbuf[160];
    size_t pos = 0;
    int n, i;
    if (!m || !out || cap < 64u) return -1;
    out[pos++] = '{';
    n = fmt_levels_fields(&m->ch[0], fbuf, sizeof(fbuf));
    if (n < 0 || pos + (size_t)n + 2u >= cap) return -1;
    memcpy(out + pos, fbuf, (size_t)n);
    pos += (size_t)n;
    for (i = 0; i < 3; ++i) {
        if (!sp_levels_channel_is_default(&m->ch[i + 1])) {
            n = fmt_levels_fields(&m->ch[i + 1], fbuf, sizeof(fbuf));
            if (n < 0) return -1;
            {
                int klen = snprintf(out + pos, cap - pos, ",\"%s\":{%s}", kNames[i], fbuf);
                if (klen <= 0 || (size_t)klen >= cap - pos) return -1;
                pos += (size_t)klen;
            }
        }
    }
    if (pos + 2u > cap) return -1;
    out[pos++] = '}';
    out[pos] = '\0';
    return (int)pos;
}

int sp_levels_encode_exec_json(const SpLevelsModel *m, char *out, size_t cap)
{
    char pbuf[640];
    int plen, n;
    if (!m || !out || cap < 80u) return -1;
    plen = sp_levels_encode_params_json(m, pbuf, sizeof(pbuf));
    if (plen < 0) return -1;
    n = snprintf(out, cap, "{\"cmd\":\"image.adjustments.levels\",\"params\":%s}", pbuf);
    return (n > 0 && (size_t)n < cap) ? n : -1;
}

int sp_levels_encode_preview_json(const SpLevelsModel *m, char *out, size_t cap)
{
    char pbuf[640];
    int plen, n;
    if (!m || !out || cap < 96u) return -1;
    plen = sp_levels_encode_params_json(m, pbuf, sizeof(pbuf));
    if (plen < 0) return -1;
    n = snprintf(out, cap,
                 "{\"cmd\":\"preview.set\",\"params\":{\"cmd\":\"image.adjustments.levels\",\"params\":%s}}",
                 pbuf);
    return (n > 0 && (size_t)n < cap) ? n : -1;
}

/* --- Classic Mac OS 9 QuickDraw Levels movable-modal dialog (340 x 356) --- */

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
    kLvModalClass    = 4u,
    kLvPopupTag      = 'mhan',
    kLvDefaultTag    = 'dflt',
    kLvW             = 340,
    kLvH             = 356,
    kLvHistX         = 42,
    kLvHistY         = 56,
    kLvHistW         = 256,
    kLvHistH         = 100
};

typedef struct {
    WindowPtr win;
    SpLevelsModel *model;
    const SpLevelsCallbacks *cb;
    MenuHandle    ch_menu;
    ControlHandle ch_popup;
    ControlHandle sl_in_b;
    ControlHandle sl_gamma;
    ControlHandle sl_in_w;
    ControlHandle sl_out_b;
    ControlHandle sl_out_w;
    ControlHandle chk_preview;
    ControlHandle btn_auto;
    ControlHandle btn_reset;
    ControlHandle btn_cancel;
    ControlHandle btn_ok;
    int dirty_preview;
    ULONGINT dirty_ticks;
    int preview_sent;
} SpLevelsUi;

static SpLevelsUi *s_live_lv = NULL;

/* Piecewise gamma slider: 0..500 -> 0.10..1.00, 500..1000 -> 1.00..9.99 */
static int gamma_to_slider(float g)
{
    int v;
    if (g <= 1.0f) v = (int)(((g - 0.10f) / 0.90f) * 500.0f + 0.5f);
    else v = 500 + (int)(((g - 1.0f) / 8.99f) * 500.0f + 0.5f);
    if (v < 0) v = 0;
    if (v > 1000) v = 1000;
    return v;
}

static float slider_to_gamma(int s)
{
    float g;
    if (s <= 500) g = 0.10f + ((float)s / 500.0f) * 0.90f;
    else g = 1.0f + ((float)(s - 500) / 500.0f) * 8.99f;
    if (g < 0.10f) g = 0.10f;
    if (g > 9.99f) g = 9.99f;
    return g;
}

void sp_levels_supply_histogram_mac(const SpLevelsHistogram *h)
{
    Rect r;
    if (!s_live_lv || !h || !h->valid) return;
    s_live_lv->model->hist = *h;
    if (s_live_lv->win) {
        GrafPtr saved;
        GetPort(&saved);
        SetPort(s_live_lv->win);
        SetRect(&r, kLvHistX, kLvHistY, kLvHistX + kLvHistW, kLvHistY + kLvHistH);
        InvalRect(&r);
        SetPort(saved);
    }
}

static void lv_sync_controls(SpLevelsUi *ui)
{
    GrafPtr saved_port;
    RGBColor saved_bg;
    const SpLevelsChannel *c = &ui->model->ch[ui->model->active_channel];
    if (!ui->win) return;
    GetPort(&saved_port);
    SetPort(ui->win);
    theme_bg_push(&saved_bg);
    if (ui->ch_popup) SetControlValue(ui->ch_popup, (short)(ui->model->active_channel + 1));
    if (ui->sl_in_b)  SetControlValue(ui->sl_in_b, (short)c->in_black);
    if (ui->sl_gamma) SetControlValue(ui->sl_gamma, (short)gamma_to_slider(c->gamma));
    if (ui->sl_in_w)  SetControlValue(ui->sl_in_w, (short)c->in_white);
    if (ui->sl_out_b) SetControlValue(ui->sl_out_b, (short)c->out_black);
    if (ui->sl_out_w) SetControlValue(ui->sl_out_w, (short)c->out_white);
    if (ui->chk_preview) SetControlValue(ui->chk_preview, (short)(ui->model->preview_enabled ? 1 : 0));
    theme_bg_pop(&saved_bg);
    SetPort(saved_port);
}

static void lv_read_slider(SpLevelsUi *ui, ControlHandle ctrl)
{
    SpLevelsChannel *c = &ui->model->ch[ui->model->active_channel];
    long ref = GetControlReference(ctrl);
    int val = (int)GetControlValue(ctrl);
    if (ref == 2) {
        c->in_black = val;
        if (c->in_black >= c->in_white - 1) c->in_black = c->in_white - 2;
    } else if (ref == 3) {
        c->gamma = slider_to_gamma(val);
    } else if (ref == 4) {
        c->in_white = val;
        if (c->in_white <= c->in_black + 1) c->in_white = c->in_black + 2;
    } else if (ref == 5) {
        c->out_black = val;
    } else if (ref == 6) {
        c->out_white = val;
    }
    sp_levels_clamp_channel(c);
}

static float approx_pow05(float g)
{
    /* Compute 0.5^g = exp(-g * ln(2)) with range reduction + Taylor series (no libm needed). */
    const float kLn2 = 0.69314718f;
    float x = g * kLn2;
    float base = 1.0f;
    float term = 1.0f;
    float sum = 1.0f;
    int i;
    if (x < 0.0f) return 1.0f;
    if (x > 8.0f) return 0.0f;
    while (x >= kLn2) {
        base *= 0.5f;
        x -= kLn2;
    }
    for (i = 1; i <= 8; ++i) {
        term *= (-x) / (float)i;
        sum += term;
    }
    x = base * sum;
    if (x < 0.0f) return 0.0f;
    if (x > 1.0f) return 1.0f;
    return x;
}

static void lv_paint_readouts_and_hist(SpLevelsUi *ui)
{
    unsigned long bg = LabSurface();
    unsigned long fg = LabText();
    const SpLevelsChannel *c = &ui->model->ch[ui->model->active_channel];
    char b0[24], b1[24], gbuf[24];
    int i;
    Rect hr;

    /* Histogram box */
    SetRect(&hr, kLvHistX - 1, kLvHistY - 1, kLvHistX + kLvHistW + 1, kLvHistY + kLvHistH + 1);
    boxFill(kLvHistX, kLvHistY, kLvHistW, kLvHistH, paper);
    if (ui->model->hist.valid) {
        const uint64_t *bins = ui->model->hist.luma;
        unsigned long bar_col = 0x404040u;
        uint64_t max_bin = 1u;
        if (ui->model->active_channel == 1) { bins = ui->model->hist.r; bar_col = 0xCC3333u; }
        else if (ui->model->active_channel == 2) { bins = ui->model->hist.g; bar_col = 0x228833u; }
        else if (ui->model->active_channel == 3) { bins = ui->model->hist.b; bar_col = 0x2255CCu; }
        for (i = 0; i < 256; ++i) {
            if (bins[i] > max_bin) max_bin = bins[i];
        }
        color(bar_col);
        for (i = 0; i < 256; ++i) {
            int bh = (int)((bins[i] * (uint64_t)(kLvHistH - 4)) / max_bin);
            if (bh > 0) {
                MoveTo((short)(kLvHistX + i), (short)(kLvHistY + kLvHistH - 1));
                LineTo((short)(kLvHistX + i), (short)(kLvHistY + kLvHistH - 1 - bh));
            }
        }
    } else {
        font(9, normal, shade);
        label(kLvHistX + 68, kLvHistY + 52, "Loading histogram...");
    }
    /* Input Black/White ticks & Gamma midpoint marker */
    {
        int mid_x = c->in_black + (int)((float)(c->in_white - c->in_black) *
                                        approx_pow05(c->gamma));
        if (mid_x < 0) mid_x = 0;
        if (mid_x > 255) mid_x = 255;
        color(0x000000u);
        MoveTo((short)(kLvHistX + c->in_black), (short)kLvHistY);
        LineTo((short)(kLvHistX + c->in_black), (short)(kLvHistY + kLvHistH - 1));
        color(0x888888u);
        MoveTo((short)(kLvHistX + mid_x), (short)kLvHistY);
        LineTo((short)(kLvHistX + mid_x), (short)(kLvHistY + kLvHistH - 1));
        color(0x3366CCu);
        MoveTo((short)(kLvHistX + c->in_white), (short)kLvHistY);
        LineTo((short)(kLvHistX + c->in_white), (short)(kLvHistY + kLvHistH - 1));
    }
    ForeColor(blackColor);
    BackColor(whiteColor);
    FrameRect(&hr);

    /* Readouts */
    boxFill(278, 174, 52, 130, bg);
    sp_fmt_u64(b0, (uint64_t)c->in_black);
    sp_fmt_fixed(gbuf, (double)c->gamma, 2);
    sp_fmt_u64(b1, (uint64_t)c->in_white);
    font(9, normal, fg);
    label(284, 190, b0);
    label(284, 214, gbuf);
    label(284, 238, b1);

    sp_fmt_u64(b0, (uint64_t)c->out_black);
    sp_fmt_u64(b1, (uint64_t)c->out_white);
    label(284, 272, b0);
    label(284, 296, b1);
    ForeColor(blackColor);
    BackColor(whiteColor);
}

static void lv_paint(SpLevelsUi *ui)
{
    unsigned long bg = LabSurface();
    unsigned long fg = LabText();
    boxFill(0, 0, kLvW, kLvH, bg);
    font(11, bold, fg);
    label(14, 21, "Levels");
    boxFill(10, 29, kLvW - 20, 1, shade);
    font(9, normal, fg);
    label(14, 48, "Channel:");
    label(14, 172, "Input Levels");
    label(14, 190, "Black");
    label(14, 214, "Gamma");
    label(14, 238, "White");
    label(14, 255, "Output Levels");
    label(14, 272, "Black");
    label(14, 296, "White");
    boxFill(10, 310, kLvW - 20, 1, shade);
    lv_paint_readouts_and_hist(ui);
    {
        RGBColor saved_bg;
        theme_bg_push(&saved_bg);
        DrawControls(ui->win);
        theme_bg_pop(&saved_bg);
    }
}

static pascal void lv_slider_action(ControlHandle ctrl, short part)
{
    SpLevelsUi *ui = s_live_lv;
    (void)part;
    if (!ui || !ctrl) return;
    lv_read_slider(ui, ctrl);
    lv_sync_controls(ui);
    SetPort(ui->win);
    lv_paint_readouts_and_hist(ui);
    theme_bg_apply();
    ui->dirty_preview = 1;
    ui->dirty_ticks = TickCount();
}

static void lv_flush_preview(SpLevelsUi *ui)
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
    len = sp_levels_encode_preview_json(ui->model, pjson, sizeof(pjson));
    if (len > 0) {
        ui->cb->on_preview_set(ui->cb->user, pjson, (uint32_t)len);
        ui->preview_sent = 1;
    }
    ui->dirty_preview = 0;
}

int sp_levels_run_modal(SpLevelsModel *m, SpAppState *st,
                        const SpLevelsCallbacks *cb)
{
    SpLevelsUi ui;
    Rect screen, r, win_b;
    Str255 t;
    Boolean is_def = true;
    GrafPtr saved_port;
    ControlActionUPP sl_upp;
    EventRecord ev;
    int done = 0, accepted = 0;

    if (!m || !st) return 0;
    memset(&ui, 0, sizeof(ui));
    ui.model = m;
    ui.cb = cb;

    screen = qd.screenBits.bounds;
    SetRect(&r,
            (short)((screen.right - kLvW) / 2),
            (short)((screen.bottom - kLvH + 24) / 2),
            (short)((screen.right + kLvW) / 2),
            (short)((screen.bottom + kLvH + 24) / 2));
    if (r.top < 42) OffsetRect(&r, 0, (short)(42 - r.top));

    GetPort(&saved_port);
    sp_state_modal_enter(st);
    if (CreateNewWindow(kLvModalClass, 0u, &r, &ui.win) != 0 || !ui.win) {
        sp_state_modal_exit(st);
        SetPort(saved_port);
        return 0;
    }
    LabPString(t, "Levels");
    SetWTitle(ui.win, t);
    (void)SetThemeWindowBackground(ui.win, 1, true); /* kThemeBrushDialogBackgroundActive */
    SetPort(ui.win);
    SetRect(&win_b, 0, 0, kLvW, kLvH);

    ui.ch_menu = NewMenu(940, (ConstStr255Param)"\000");
    if (ui.ch_menu) {
        LabPString(t, "RGB");   AppendMenu(ui.ch_menu, t);
        LabPString(t, "Red");   AppendMenu(ui.ch_menu, t);
        LabPString(t, "Green"); AppendMenu(ui.ch_menu, t);
        LabPString(t, "Blue");  AppendMenu(ui.ch_menu, t);
        InsertMenu(ui.ch_menu, -1);
    }
    SetRect(&r, 70, 34, 180, 54);
    ui.ch_popup = NewControl(ui.win, &r, (ConstStr255Param)"\000", true, 0, 940, 0, SP_CTRL_POPUP_BUTTON, 1);
    if (ui.ch_popup && ui.ch_menu) {
        (void)SetControlData(ui.ch_popup, 0, kLvPopupTag, sizeof(MenuHandle), &ui.ch_menu);
        SetControlMaximum(ui.ch_popup, 4);
        SetControlValue(ui.ch_popup, 1);
    }

    SetRect(&r, 64, 178, 272, 196);
    ui.sl_in_b = NewControl(ui.win, &r, (ConstStr255Param)"\000", true, 0, 0, 253, SP_CTRL_SLIDER, 2);
    SetRect(&r, 64, 202, 272, 220);
    ui.sl_gamma = NewControl(ui.win, &r, (ConstStr255Param)"\000", true, 500, 0, 1000, SP_CTRL_SLIDER, 3);
    SetRect(&r, 64, 226, 272, 244);
    ui.sl_in_w = NewControl(ui.win, &r, (ConstStr255Param)"\000", true, 255, 2, 255, SP_CTRL_SLIDER, 4);
    SetRect(&r, 64, 260, 272, 278);
    ui.sl_out_b = NewControl(ui.win, &r, (ConstStr255Param)"\000", true, 0, 0, 255, SP_CTRL_SLIDER, 5);
    SetRect(&r, 64, 284, 272, 302);
    ui.sl_out_w = NewControl(ui.win, &r, (ConstStr255Param)"\000", true, 255, 0, 255, SP_CTRL_SLIDER, 6);

    LabPString(t, "Preview");
    SetRect(&r, 14, 322, 86, 342);
    ui.chk_preview = NewControl(ui.win, &r, t, true, (short)(m->preview_enabled ? 1 : 0), 0, 1, SP_CTRL_CHECK_BOX, 10);
    LabPString(t, "Auto");
    SetRect(&r, 94, 321, 144, 343);
    ui.btn_auto = NewControl(ui.win, &r, t, true, 0, 0, 1, SP_CTRL_PUSH_BUTTON, 11);
    LabPString(t, "Reset");
    SetRect(&r, 152, 321, 206, 343);
    ui.btn_reset = NewControl(ui.win, &r, t, true, 0, 0, 1, SP_CTRL_PUSH_BUTTON, 12);
    LabPString(t, "Cancel");
    SetRect(&r, 214, 321, 272, 343);
    ui.btn_cancel = NewControl(ui.win, &r, t, true, 0, 0, 1, SP_CTRL_PUSH_BUTTON, 13);
    LabPString(t, "OK");
    SetRect(&r, 280, 321, 326, 343);
    ui.btn_ok = NewControl(ui.win, &r, t, true, 0, 0, 1, SP_CTRL_PUSH_BUTTON, 14);
    if (ui.btn_ok) {
        (void)SetControlData(ui.btn_ok, 0, kLvDefaultTag, sizeof(Boolean), &is_def);
    }

    lv_sync_controls(&ui);
    ShowWindow(ui.win);
    SelectWindow(ui.win);
    s_live_lv = &ui;
    sl_upp = NewControlActionUPP(lv_slider_action);

    if (cb && cb->on_request_histogram) cb->on_request_histogram(cb->user);

    while (!done) {
        unsigned delay = 4u;
        if (ui.dirty_preview && (uint32_t)(TickCount() - ui.dirty_ticks) >= 6u) {
            lv_flush_preview(&ui);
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
                lv_paint(&ui);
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
            } else if (part == inContent) {
                Point local = ev.where;
                ControlHandle ctrl = NULL;
                SetPort(ui.win);
                GlobalToLocal(&local);
                if (FindControl(local, ui.win, &ctrl) && ctrl) {
                    long ref = GetControlReference(ctrl);
                    ControlActionUPP use_upp = (ref >= 2 && ref <= 6) ? sl_upp : NULL;
                    RGBColor saved_bg;
                    short cpart;
                    theme_bg_push(&saved_bg);
                    cpart = TrackControl(ctrl, local, use_upp);
                    theme_bg_pop(&saved_bg);
                    if (ref >= 2 && ref <= 6) {
                        lv_read_slider(&ui, ctrl);
                        lv_sync_controls(&ui);
                        lv_paint_readouts_and_hist(&ui);
                        ui.dirty_preview = 1;
                        ui.dirty_ticks = TickCount();
                    } else if (ref == 1 && cpart) {
                        int ch_idx = (int)GetControlValue(ctrl) - 1;
                        if (ch_idx < 0) ch_idx = 0;
                        if (ch_idx > 3) ch_idx = 3;
                        m->active_channel = ch_idx;
                        lv_sync_controls(&ui);
                        InvalRect(&win_b);
                    } else if (ref == 10 && cpart) {
                        m->preview_enabled = !m->preview_enabled;
                        theme_bg_push(&saved_bg);
                        SetControlValue(ctrl, (short)(m->preview_enabled ? 1 : 0));
                        theme_bg_pop(&saved_bg);
                        lv_flush_preview(&ui);
                    } else if (ref == 11 && cpart) {
                        sp_levels_auto(m);
                        lv_sync_controls(&ui);
                        lv_paint_readouts_and_hist(&ui);
                        ui.dirty_preview = 1;
                        ui.dirty_ticks = TickCount();
                    } else if (ref == 12 && cpart) {
                        sp_levels_reset_channel(m, m->active_channel);
                        lv_sync_controls(&ui);
                        lv_paint_readouts_and_hist(&ui);
                        ui.dirty_preview = 1;
                        ui.dirty_ticks = TickCount();
                    } else if (ref == 13 && cpart) {
                        accepted = 0; done = 1;
                    } else if (ref == 14 && cpart) {
                        accepted = 1; done = 1;
                    }
                }
            }
        }
    }

    s_live_lv = NULL;
    if (sl_upp) DisposeControlActionUPP(sl_upp);
    /* Only clear preview on Cancel/close; OK commits via record_edit which clears preview. */
    if (!accepted && ui.preview_sent && cb && cb->on_preview_clear) {
        cb->on_preview_clear(cb->user);
    }
    KillControls(ui.win);
    if (ui.ch_menu) { DeleteMenu(940); DisposeMenu(ui.ch_menu); }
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
