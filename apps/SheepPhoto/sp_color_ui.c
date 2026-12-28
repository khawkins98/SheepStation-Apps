#include "sp_color_ui.h"

#include <stdio.h>
#include <string.h>

/* 48 curated Photoshop-style classic swatches: 6 rows x 8 cols. */
static const uint8_t kSwatches[SP_COLOR_SWATCH_COUNT][3] = {
    /* Row 0: Grayscale ramp */
    {0, 0, 0},       {36, 36, 36},    {72, 72, 72},    {108, 108, 108},
    {144, 144, 144}, {180, 180, 180}, {216, 216, 216}, {255, 255, 255},
    /* Row 1: Pure primaries & secondaries */
    {255, 0, 0},     {255, 128, 0},   {255, 255, 0},   {0, 204, 0},
    {0, 204, 204},   {0, 102, 255},   {128, 0, 255},   {255, 0, 204},
    /* Row 2: Deep / rich tones */
    {128, 0, 0},     {153, 64, 0},    {153, 128, 0},   {0, 102, 34},
    {0, 102, 128},   {0, 48, 140},    {76, 0, 140},    {140, 0, 96},
    /* Row 3: Pastels */
    {255, 179, 179}, {255, 214, 179}, {255, 250, 179}, {179, 240, 192},
    {179, 236, 242}, {179, 209, 255}, {214, 186, 255}, {255, 186, 235},
    /* Row 4: Warm earth & skin tones */
    {242, 209, 179}, {224, 172, 128}, {198, 134, 66},  {141, 85, 36},
    {92, 56, 36},    {184, 115, 51},  {204, 153, 102}, {153, 102, 51},
    /* Row 5: Cool slate, classic Mac UI & sea tones */
    {24, 88, 180},   {48, 102, 170},  {109, 164, 218}, {36, 136, 105},
    {125, 199, 164}, {67, 73, 86},    {23, 33, 57},    {204, 204, 221}
};

enum {
    kSwGridX0  = 11,
    kSwGridY0  = 116,
    kSwCellW   = 20,
    kSwCellH   = 13,
    kSwGapX    = 2,
    kSwGapY    = 2,
    kFgX       = 10,
    kFgY       = 8,
    kFgW       = 22,
    kFgH       = 20,
    kBgX       = 22,
    kBgY       = 18,
    kBgW       = 22,
    kBgH       = 20
};

static int clamp_i(int v, int lo, int hi)
{
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

void sp_color_rgb_to_hsb(uint8_t r, uint8_t g, uint8_t b,
                         int *out_h, int *out_s, int *out_b)
{
    int ri = (int)r, gi = (int)g, bi = (int)b;
    int max_v = ri;
    int min_v = ri;
    int delta, hue = 0, sat = 0, bri = 0;

    if (gi > max_v) max_v = gi;
    if (bi > max_v) max_v = bi;
    if (gi < min_v) min_v = gi;
    if (bi < min_v) min_v = bi;
    delta = max_v - min_v;

    bri = (max_v * 100 + 127) / 255;
    if (max_v > 0) {
        sat = (delta * 100 + (max_v / 2)) / max_v;
    }
    if (delta > 0) {
        int raw;
        if (max_v == ri) {
            raw = ((gi - bi) * 60) / delta;
            if (raw < 0) raw += 360;
        } else if (max_v == gi) {
            raw = 120 + ((bi - ri) * 60) / delta;
        } else {
            raw = 240 + ((ri - gi) * 60) / delta;
        }
        hue = raw % 360;
        if (hue < 0) hue += 360;
    }

    if (out_h) *out_h = clamp_i(hue, 0, 360);
    if (out_s) *out_s = clamp_i(sat, 0, 100);
    if (out_b) *out_b = clamp_i(bri, 0, 100);
}

void sp_color_hsb_to_rgb(int h, int s, int b,
                         uint8_t *out_r, uint8_t *out_g, uint8_t *out_b)
{
    int hh = h % 360;
    int ss = clamp_i(s, 0, 100);
    int bb = clamp_i(b, 0, 100);
    int v = (bb * 255 + 50) / 100;
    int r = v, g = v, bl = v;

    if (hh < 0) hh += 360;
    if (ss > 0) {
        int sector = hh / 60;
        int frac = hh % 60;
        int p = (v * (100 - ss) + 50) / 100;
        int q = (v * (6000 - ss * frac) + 3000) / 6000;
        int t = (v * (6000 - ss * (60 - frac)) + 3000) / 6000;
        switch (sector % 6) {
        case 0: r = v; g = t; bl = p; break;
        case 1: r = q; g = v; bl = p; break;
        case 2: r = p; g = v; bl = t; break;
        case 3: r = p; g = q; bl = v; break;
        case 4: r = t; g = p; bl = v; break;
        default: r = v; g = p; bl = q; break;
        }
    }

    if (out_r) *out_r = (uint8_t)clamp_i(r, 0, 255);
    if (out_g) *out_g = (uint8_t)clamp_i(g, 0, 255);
    if (out_b) *out_b = (uint8_t)clamp_i(bl, 0, 255);
}

void sp_color_fmt_hex(const uint8_t rgba[4], char out[8])
{
    static const char kHex[17] = "0123456789ABCDEF";
    if (!out) return;
    if (!rgba) {
        memcpy(out, "#000000", 8);
        return;
    }
    out[0] = '#';
    out[1] = kHex[(rgba[0] >> 4) & 0x0Fu];
    out[2] = kHex[rgba[0] & 0x0Fu];
    out[3] = kHex[(rgba[1] >> 4) & 0x0Fu];
    out[4] = kHex[rgba[1] & 0x0Fu];
    out[5] = kHex[(rgba[2] >> 4) & 0x0Fu];
    out[6] = kHex[rgba[2] & 0x0Fu];
    out[7] = '\0';
}

int sp_color_swatch_count(void)
{
    return SP_COLOR_SWATCH_COUNT;
}

int sp_color_swatch_get(int idx, uint8_t out_rgb[3])
{
    if (idx < 0 || idx >= SP_COLOR_SWATCH_COUNT) return 0;
    if (out_rgb) {
        out_rgb[0] = kSwatches[idx][0];
        out_rgb[1] = kSwatches[idx][1];
        out_rgb[2] = kSwatches[idx][2];
    }
    return 1;
}

int sp_color_swatch_hit(int lx, int ly, int *out_idx)
{
    int col, row, rx, ry;
    if (lx < kSwGridX0 || ly < kSwGridY0) return 0;
    col = (lx - kSwGridX0) / (kSwCellW + kSwGapX);
    row = (ly - kSwGridY0) / (kSwCellH + kSwGapY);
    rx = (lx - kSwGridX0) % (kSwCellW + kSwGapX);
    ry = (ly - kSwGridY0) % (kSwCellH + kSwGapY);
    if (col < 0 || col >= SP_COLOR_SWATCH_COLS ||
        row < 0 || row >= SP_COLOR_SWATCH_ROWS) return 0;
    if (rx >= kSwCellW || ry >= kSwCellH) return 0;
    if (out_idx) *out_idx = row * SP_COLOR_SWATCH_COLS + col;
    return 1;
}

int sp_color_hit_fg_swatch(int lx, int ly)
{
    return (lx >= kFgX && lx <= kFgX + kFgW && ly >= kFgY && ly <= kFgY + kFgH);
}

int sp_color_hit_bg_swatch(int lx, int ly)
{
    return (lx >= kBgX && lx <= kBgX + kBgW && ly >= kBgY && ly <= kBgY + kBgH &&
            !sp_color_hit_fg_swatch(lx, ly));
}

#if !defined(SP_HOST_TEST)
#include "Platinum.h"
#include "LabKit.h"
#include "LabSave.h"
#include "sp_dialog.h"
#include "sp_tools_ui.h"

extern pascal LONGINT CreateNewWindow(UInt32 windowClass, UInt32 attributes,
                                      const Rect *contentBounds, WindowPtr *outWindow);
extern pascal LONGINT SetThemeWindowBackground(WindowPtr inWindow, short inBrush,
                                               Boolean inUpdate);
extern pascal LONGINT SetThemeBackground(short inBrush, short inDepth,
                                         Boolean inColorDev);
extern pascal LONGINT GetThemeBrushAsColor(short inBrush, short inDepth,
                                           Boolean inColorDev, RGBColor *outColor);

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
    kCFloatClass     = 5u,
    kCFloatCloseAttr = 1u,
    kCTabH           = 18,
    kCSwMacY0        = 34,
    kCSwMacCellW     = 20,
    kCSwMacCellH     = 22,
    kCSwMacGap       = 2
};

static WindowPtr     s_color_win = NULL;
static ControlHandle s_mode_btn = NULL;
static ControlHandle s_sliders[3] = {NULL, NULL, NULL};
static int           s_hsb_mode = 0;
static SpAppState   *s_live_st = NULL;
static SpColorChangedFn s_live_cb = NULL;
static void         *s_live_user = NULL;

WindowPtr sp_color_ui_win(void) { return s_color_win; }

static void draw_color_tabs(int active_tab, unsigned long bg, unsigned long fg)
{
    static const char *const kTabs[2] = {"Color", "Swatches"};
    int i, tw = SP_COLOR_PALETTE_W / 2;
    for (i = 0; i < 2; ++i) {
        int tx = i * tw;
        int w = (i == 1) ? (SP_COLOR_PALETTE_W - tx) : tw;
        int act = (i == active_tab);
        bevel(tx, 0, w, kCTabH, act ? paper : bg, act ? 1 : 0);
        color(fg);
        font(9, act ? bold : normal, fg);
        clipped(tx + 8, 12, w - 12, (char *)kTabs[i]);
    }
    boxFill(0, kCTabH, SP_COLOR_PALETTE_W, 1, shade);
}

static void apply_sliders_to_state(SpAppState *st)
{
    int v0, v1, v2;
    if (!st || !s_sliders[0] || !s_sliders[1] || !s_sliders[2]) return;
    v0 = (int)GetControlValue(s_sliders[0]);
    v1 = (int)GetControlValue(s_sliders[1]);
    v2 = (int)GetControlValue(s_sliders[2]);
    if (s_hsb_mode) {
        sp_color_hsb_to_rgb(v0, v1, v2,
                            &st->fg_rgba[0], &st->fg_rgba[1], &st->fg_rgba[2]);
    } else {
        st->fg_rgba[0] = (uint8_t)clamp_i(v0, 0, 255);
        st->fg_rgba[1] = (uint8_t)clamp_i(v1, 0, 255);
        st->fg_rgba[2] = (uint8_t)clamp_i(v2, 0, 255);
    }
    st->fg_rgba[3] = 255u;
    memcpy(st->brush_rgba, st->fg_rgba, 4);
}

static pascal void color_slider_action(ControlHandle ctrl, short part)
{
    GrafPtr saved_port;
    (void)ctrl;
    (void)part;
    if (!s_live_st) return;
    GetPort(&saved_port);
    apply_sliders_to_state(s_live_st);
    sp_color_ui_refresh_mac(s_live_st);
    if (s_live_cb) s_live_cb(s_live_user);
    if (s_color_win) {
        SetPort(s_color_win);
        theme_bg_apply();
    }
    SetPort(saved_port);
}

int sp_color_ui_create_mac(const SpLayout *layout)
{
    Rect r;
    Str255 t;
    int i;
    if (!layout) return 0;

    SetRect(&r, (short)layout->color_x, (short)layout->color_y,
            (short)(layout->color_x + SP_COLOR_PALETTE_W),
            (short)(layout->color_y + SP_COLOR_PALETTE_H));
    if (CreateNewWindow(kCFloatClass, kCFloatCloseAttr, &r, &s_color_win) != 0 || !s_color_win) {
        return 0;
    }
    LabPString(t, "Color & Swatches");
    SetWTitle(s_color_win, t);
    (void)SetThemeWindowBackground(s_color_win, 1, true);
    SetPort(s_color_win);

    LabPString(t, "HSB");
    SetRect(&r, 134, 30, 186, 50);
    s_mode_btn = NewControl(s_color_win, &r, t, true, 0, 0, 1, SP_CTRL_PUSH_BUTTON, 4);

    for (i = 0; i < 3; ++i) {
        short sy = (short)(68 + i * 26);
        SetRect(&r, 28, sy, 152, (short)(sy + 18));
        s_sliders[i] = NewControl(s_color_win, &r, (ConstStr255Param)"\000", true,
                                  0, 0, 255, SP_CTRL_SLIDER, (long)(i + 1));
    }
    if (layout->color_default_vis) ShowWindow(s_color_win);
    return 1;
}

void sp_color_ui_dispose_mac(void)
{
    if (s_color_win) {
        KillControls(s_color_win);
        DisposeWindow(s_color_win);
        s_color_win = NULL;
    }
    s_mode_btn = NULL;
    s_sliders[0] = s_sliders[1] = s_sliders[2] = NULL;
}

void sp_color_ui_show_mac(int visible)
{
    if (!s_color_win) return;
    if (visible) { ShowWindow(s_color_win); BringToFront(s_color_win); }
    else HideWindow(s_color_win);
}

void sp_color_ui_sync_mac(const SpAppState *st)
{
    Str255 t;
    GrafPtr saved_port;
    RGBColor saved_bg;
    int tab = 0, show_ctrls;
    int i;
    if (!s_color_win || !st) return;
    GetPort(&saved_port);
    SetPort(s_color_win);
    theme_bg_push(&saved_bg);
    tab = (int)st->dock_active_tab[SP_DOCK_COLOR];
    show_ctrls = (tab == 0);
    if (s_mode_btn) {
        if (show_ctrls) ShowControl(s_mode_btn);
        else HideControl(s_mode_btn);
        LabPString(t, s_hsb_mode ? "RGB" : "HSB");
        SetControlTitle(s_mode_btn, t);
    }
    for (i = 0; i < 3; ++i) {
        if (!s_sliders[i]) continue;
        if (show_ctrls) ShowControl(s_sliders[i]);
        else HideControl(s_sliders[i]);
    }
    if (s_hsb_mode) {
        int h = 0, s = 0, b = 0;
        sp_color_rgb_to_hsb(st->fg_rgba[0], st->fg_rgba[1], st->fg_rgba[2], &h, &s, &b);
        if (s_sliders[0]) { SetControlMaximum(s_sliders[0], 360); SetControlValue(s_sliders[0], (short)h); }
        if (s_sliders[1]) { SetControlMaximum(s_sliders[1], 100); SetControlValue(s_sliders[1], (short)s); }
        if (s_sliders[2]) { SetControlMaximum(s_sliders[2], 100); SetControlValue(s_sliders[2], (short)b); }
    } else {
        if (s_sliders[0]) { SetControlMaximum(s_sliders[0], 255); SetControlValue(s_sliders[0], (short)st->fg_rgba[0]); }
        if (s_sliders[1]) { SetControlMaximum(s_sliders[1], 255); SetControlValue(s_sliders[1], (short)st->fg_rgba[1]); }
        if (s_sliders[2]) { SetControlMaximum(s_sliders[2], 255); SetControlValue(s_sliders[2], (short)st->fg_rgba[2]); }
    }
    theme_bg_pop(&saved_bg);
    SetPort(saved_port);
}

void sp_color_ui_refresh_mac(const SpAppState *st)
{
    Rect r;
    GrafPtr saved;
    if (!s_color_win) return;
    if (st) sp_color_ui_sync_mac(st);
    GetPort(&saved);
    SetPort(s_color_win);
    SetRect(&r, 0, 0, SP_COLOR_PALETTE_W, SP_COLOR_PALETTE_H);
    InvalRect(&r);
    SetPort(saved);
}

void sp_color_ui_paint_mac(const SpAppState *st)
{
    unsigned long bg = LabSurface();
    unsigned long fg = LabText();
    unsigned long fg_col, bg_col;
    char hex[8], buf[32];
    int vals[3];
    static const char *const kRgbLbl[3] = {"R", "G", "B"};
    static const char *const kHsbLbl[3] = {"H", "S", "B"};
    int i, row, col;
    Rect clip_r;
    RgnHandle saved_clip;

    if (!s_color_win || !st) return;
    saved_clip = NewRgn();
    if (saved_clip) GetClip(saved_clip);
    SetRect(&clip_r, 0, 0, SP_COLOR_PALETTE_W, SP_COLOR_PALETTE_H);
    ClipRect(&clip_r);

    boxFill(0, 0, SP_COLOR_PALETTE_W, SP_COLOR_PALETTE_H, bg);
    draw_color_tabs((int)st->dock_active_tab[SP_DOCK_COLOR], bg, fg);

    if (st->dock_active_tab[SP_DOCK_COLOR] == 1u) {
        /* Tab 1: Full curated 6x8 Swatches grid. */
        for (row = 0; row < SP_COLOR_SWATCH_ROWS; ++row) {
            for (col = 0; col < SP_COLOR_SWATCH_COLS; ++col) {
                int idx = row * SP_COLOR_SWATCH_COLS + col;
                int sx = kSwGridX0 + col * (kCSwMacCellW + kCSwMacGap);
                int sy = kCSwMacY0 + row * (kCSwMacCellH + kCSwMacGap);
                unsigned long col_rgb = ((unsigned long)kSwatches[idx][0] << 16) |
                                        ((unsigned long)kSwatches[idx][1] << 8) |
                                        (unsigned long)kSwatches[idx][2];
                int match = (kSwatches[idx][0] == st->fg_rgba[0] &&
                             kSwatches[idx][1] == st->fg_rgba[1] &&
                             kSwatches[idx][2] == st->fg_rgba[2]);
                bevel(sx, sy, kCSwMacCellW, kCSwMacCellH, col_rgb, match ? 0 : 1);
                if (match) {
                    Rect mr;
                    SetRect(&mr, (short)sx, (short)sy,
                            (short)(sx + kCSwMacCellW), (short)(sy + kCSwMacCellH));
                    color(fg);
                    FrameRect(&mr);
                }
            }
        }
        sp_color_fmt_hex(st->fg_rgba, hex);
        color(fg);
        font(9, normal, fg);
        snprintf(buf, sizeof(buf), "FG %s", hex);
        label(11, 198, buf);
        clipped(84, 198, 102, "Opt-click = BG");
        if (saved_clip) {
            SetClip(saved_clip);
            DisposeRgn(saved_clip);
        }
        return;
    }

    fg_col = ((unsigned long)st->fg_rgba[0] << 16) |
             ((unsigned long)st->fg_rgba[1] << 8) |
             (unsigned long)st->fg_rgba[2];
    bg_col = ((unsigned long)st->bg_rgba[0] << 16) |
             ((unsigned long)st->bg_rgba[1] << 8) |
             (unsigned long)st->bg_rgba[2];

    /* Overlapping live FG / BG swatches + hex label. */
    bevel(kBgX, kBgY + kCTabH, kBgW, kBgH, bg_col, 1);
    bevel(kFgX, kFgY + kCTabH, kFgW, kFgH, fg_col, 1);
    sp_color_fmt_hex(st->fg_rgba, hex);
    color(fg);
    font(9, bold, fg);
    label(52, 44, hex);

    if (s_hsb_mode) {
        sp_color_rgb_to_hsb(st->fg_rgba[0], st->fg_rgba[1], st->fg_rgba[2],
                            &vals[0], &vals[1], &vals[2]);
    } else {
        vals[0] = (int)st->fg_rgba[0];
        vals[1] = (int)st->fg_rgba[1];
        vals[2] = (int)st->fg_rgba[2];
    }
    font(9, normal, fg);
    for (i = 0; i < 3; ++i) {
        int ty = 80 + i * 26;
        label(11, ty, s_hsb_mode ? kHsbLbl[i] : kRgbLbl[i]);
        snprintf(buf, sizeof(buf), "%d", vals[i]);
        label(158, ty, buf);
    }

    /* Quick preview ramp bar at bottom of Color tab. */
    boxFill(10, 158, SP_COLOR_PALETTE_W - 20, 1, shade);
    bevel(10, 166, SP_COLOR_PALETTE_W - 20, 22, fg_col, 1);
    color(fg);
    font(9, normal, fg);
    snprintf(buf, sizeof(buf), "R %u  G %u  B %u",
             (unsigned)st->fg_rgba[0], (unsigned)st->fg_rgba[1], (unsigned)st->fg_rgba[2]);
    label(12, 202, buf);

    {
        RGBColor saved_bg;
        theme_bg_push(&saved_bg);
        DrawControls(s_color_win);
        theme_bg_pop(&saved_bg);
    }
    if (saved_clip) {
        SetClip(saved_clip);
        DisposeRgn(saved_clip);
    }
}

void sp_color_ui_click_mac(SpAppState *st, Point local, unsigned modifiers,
                           SpColorChangedFn on_changed, void *user)
{
    ControlHandle ctrl = NULL;
    int sidx = -1;
    if (!s_color_win || !st) return;
    SetPort(s_color_win);

    if (local.v >= 0 && local.v < kCTabH) {
        int new_tab = (local.h < SP_COLOR_PALETTE_W / 2) ? 0 : 1;
        if (sp_state_set_dock_tab(st, SP_DOCK_COLOR, (uint32_t)new_tab)) {
            sp_color_ui_refresh_mac(st);
        }
        return;
    }

    if (st->dock_active_tab[SP_DOCK_COLOR] == 1u) {
        if (local.h >= kSwGridX0 && local.v >= kCSwMacY0) {
            int col = (local.h - kSwGridX0) / (kCSwMacCellW + kCSwMacGap);
            int row = (local.v - kCSwMacY0) / (kCSwMacCellH + kCSwMacGap);
            int rx = (local.h - kSwGridX0) % (kCSwMacCellW + kCSwMacGap);
            int ry = (local.v - kCSwMacY0) % (kCSwMacCellH + kCSwMacGap);
            if (col >= 0 && col < SP_COLOR_SWATCH_COLS &&
                row >= 0 && row < SP_COLOR_SWATCH_ROWS &&
                rx < kCSwMacCellW && ry < kCSwMacCellH) {
                sidx = row * SP_COLOR_SWATCH_COLS + col;
                uint8_t *dst = ((modifiers & optionKey) != 0) ? st->bg_rgba : st->fg_rgba;
                dst[0] = kSwatches[sidx][0];
                dst[1] = kSwatches[sidx][1];
                dst[2] = kSwatches[sidx][2];
                dst[3] = 255u;
                if ((modifiers & optionKey) == 0) {
                    memcpy(st->brush_rgba, st->fg_rgba, 4);
                }
                sp_color_ui_refresh_mac(st);
                if (on_changed) on_changed(user);
            }
        }
        return;
    }

    if (FindControl(local, s_color_win, &ctrl) && ctrl) {
        long ref = GetControlReference(ctrl);
        if (ref == 4) {
            RGBColor saved_bg;
            short hit_part;
            theme_bg_push(&saved_bg);
            hit_part = TrackControl(ctrl, local, NULL);
            theme_bg_pop(&saved_bg);
            if (hit_part) {
                s_hsb_mode = !s_hsb_mode;
                sp_color_ui_refresh_mac(st);
            }
            return;
        }
        if (ref >= 1 && ref <= 3) {
            ControlActionUPP upp = NewControlActionUPP(color_slider_action);
            RGBColor saved_bg;
            s_live_st = st;
            s_live_cb = on_changed;
            s_live_user = user;
            theme_bg_push(&saved_bg);
            (void)TrackControl(ctrl, local, upp);
            theme_bg_pop(&saved_bg);
            if (upp) DisposeControlActionUPP(upp);
            s_live_st = NULL;
            s_live_cb = NULL;
            s_live_user = NULL;
            apply_sliders_to_state(st);
            sp_color_ui_refresh_mac(st);
            if (on_changed) on_changed(user);
            return;
        }
    }

    if (sp_color_hit_fg_swatch(local.h, local.v - kCTabH)) {
        sp_tools_ui_pick_color_mac(st, "Foreground Color", st->fg_rgba);
        memcpy(st->brush_rgba, st->fg_rgba, 4);
        sp_color_ui_refresh_mac(st);
        if (on_changed) on_changed(user);
        return;
    }
    if (sp_color_hit_bg_swatch(local.h, local.v - kCTabH)) {
        sp_tools_ui_pick_color_mac(st, "Background Color", st->bg_rgba);
        sp_color_ui_refresh_mac(st);
        if (on_changed) on_changed(user);
        return;
    }
    if (local.h >= 10 && local.h <= SP_COLOR_PALETTE_W - 10 &&
        local.v >= 166 && local.v <= 188) {
        sp_tools_ui_pick_color_mac(st, "Foreground Color", st->fg_rgba);
        memcpy(st->brush_rgba, st->fg_rgba, 4);
        sp_color_ui_refresh_mac(st);
        if (on_changed) on_changed(user);
        return;
    }
    if (sp_color_swatch_hit(local.h, local.v, &sidx) && sidx >= 0) {
        uint8_t *dst = ((modifiers & optionKey) != 0) ? st->bg_rgba : st->fg_rgba;
        dst[0] = kSwatches[sidx][0];
        dst[1] = kSwatches[sidx][1];
        dst[2] = kSwatches[sidx][2];
        dst[3] = 255u;
        if ((modifiers & optionKey) == 0) {
            memcpy(st->brush_rgba, st->fg_rgba, 4);
        }
        sp_color_ui_refresh_mac(st);
        if (on_changed) on_changed(user);
    }
}

#endif /* !SP_HOST_TEST */
