#include "sp_info_ui.h"
#include "sp_menus.h"

#include <stdio.h>
#include <string.h>

int sp_info_slider_to_zoom(int pos)
{
    if (pos < 0) pos = 0;
    if (pos >= (int)SP_ZOOM_PRESET_COUNT) pos = (int)SP_ZOOM_PRESET_COUNT - 1;
    return sp_zoom_preset_pct((uint32_t)pos);
}

int sp_info_zoom_to_slider(int zoom_pct)
{
    uint32_t i;
    int best = 4; /* 100% */
    int best_dist = 100000;
    for (i = 0; i < SP_ZOOM_PRESET_COUNT; ++i) {
        int z = sp_zoom_preset_pct(i);
        int d = (z > zoom_pct) ? (z - zoom_pct) : (zoom_pct - z);
        if (d < best_dist) {
            best_dist = d;
            best = (int)i;
        }
    }
    return best;
}

void sp_info_format_cursor(const SpAppState *st, char *out, size_t cap)
{
    if (!out || cap == 0u) return;
    if (!st || !st->doc_loaded || !st->has_cursor) {
        snprintf(out, cap, "X: --   Y: --");
        return;
    }
    snprintf(out, cap, "X: %d   Y: %d", st->cursor_doc_x, st->cursor_doc_y);
}

void sp_info_format_rgba(const SpAppState *st, char *out, size_t cap)
{
    if (!out || cap == 0u) return;
    if (!st || !st->has_sample) {
        snprintf(out, cap, "RGBA: --, --, --, --");
        return;
    }
    snprintf(out, cap, "RGBA: %u, %u, %u, %u",
             (unsigned)st->sample_rgba[0], (unsigned)st->sample_rgba[1],
             (unsigned)st->sample_rgba[2], (unsigned)st->sample_rgba[3]);
}

void sp_info_format_sel(const SpAppState *st, char *out, size_t cap)
{
    if (!out || cap == 0u) return;
    if (!st || !st->doc_loaded || !st->has_selection ||
        st->sel_bounds_w <= 0 || st->sel_bounds_h <= 0) {
        snprintf(out, cap, "Sel: None");
        return;
    }
    snprintf(out, cap, "Sel: %d x %d px", st->sel_bounds_w, st->sel_bounds_h);
}

void sp_info_format_doc(const SpAppState *st, char *out, size_t cap)
{
    char wb[24], hb[24];
    if (!out || cap == 0u) return;
    if (!st || !st->doc_loaded) {
        snprintf(out, cap, "Doc: None");
        return;
    }
    sp_fmt_u64(wb, (uint64_t)st->doc_w);
    sp_fmt_u64(hb, (uint64_t)st->doc_h);
    snprintf(out, cap, "%sx%s  %s", wb, hb,
             st->color_mode[0] ? st->color_mode : "RGBA/8");
}

#if !defined(SP_HOST_TEST)
#include "LabKit.h"
#include "LabSave.h"
#include "Platinum.h"
#include "sp_dialog.h"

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
    kIFloatClass     = 5u,
    kIFloatCloseAttr = 1u,
    kITabH           = 18,
    kIMapX           = 66,
    kIMapY           = 26,
    kIMapW           = 64,
    kIMapH           = 64
};

static WindowPtr     s_info_win = NULL;
static ControlHandle s_zoom_slider = NULL;
static ControlHandle s_btn_100 = NULL;
static ControlHandle s_btn_fit = NULL;
static ControlHandle s_btn_hist = NULL;

static GWorldPtr     s_map_gw = NULL;
static int           s_map_w = 0;
static int           s_map_h = 0;
static uint32_t      s_map_rev = 0u;
static SpLevelsHistogram s_hist;
static int           s_hist_valid = 0;
static SpInfoPanFn   s_pan_cb = NULL;
static void         *s_pan_user = NULL;

WindowPtr sp_info_ui_win(void) { return s_info_win; }

void sp_info_ui_set_minimap_mac(GWorldPtr gw, int w, int h, uint32_t doc_rev)
{
    s_map_gw = gw;
    s_map_w = w;
    s_map_h = h;
    s_map_rev = doc_rev;
}

void sp_info_ui_set_histogram_mac(const SpLevelsHistogram *hist)
{
    if (!hist) { s_hist_valid = 0; return; }
    s_hist = *hist;
    s_hist_valid = 1;
}

void sp_info_ui_set_pan_cb_mac(SpInfoPanFn on_pan, void *user)
{
    s_pan_cb = on_pan;
    s_pan_user = user;
}

static void draw_info_tabs(int active_tab, unsigned long bg, unsigned long fg)
{
    static const char *const kTabs[3] = {"Nav", "Info", "Hist"};
    int i, tw = SP_INFO_PALETTE_W / 3;
    for (i = 0; i < 3; ++i) {
        int tx = i * tw;
        int w = (i == 2) ? (SP_INFO_PALETTE_W - tx) : tw;
        int act = (i == active_tab);
        bevel(tx, 0, w, kITabH, act ? paper : bg, act ? 1 : 0);
        color(fg);
        font(9, act ? bold : normal, fg);
        clipped(tx + 8, 12, w - 12, (char *)kTabs[i]);
    }
    boxFill(0, kITabH, SP_INFO_PALETTE_W, 1, shade);
}

int sp_info_ui_create_mac(const SpLayout *layout)
{
    Rect r;
    Str255 t;
    if (!layout) return 0;

    SetRect(&r, (short)layout->info_x, (short)layout->info_y,
            (short)(layout->info_x + SP_INFO_PALETTE_W),
            (short)(layout->info_y + SP_INFO_PALETTE_H));
    if (CreateNewWindow(kIFloatClass, kIFloatCloseAttr, &r, &s_info_win) != 0 || !s_info_win) {
        return 0;
    }
    LabPString(t, "Navigator & Info");
    SetWTitle(s_info_win, t);
    (void)SetThemeWindowBackground(s_info_win, 1, true);
    SetPort(s_info_win);

    SetRect(&r, 10, 108, 146, 126);
    s_zoom_slider = NewControl(s_info_win, &r, (ConstStr255Param)"\000", true,
                               4, 0, (short)(SP_ZOOM_PRESET_COUNT - 1u),
                               SP_CTRL_SLIDER, 1);

    LabPString(t, "100%");
    SetRect(&r, 10, 134, 74, 154);
    s_btn_100 = NewControl(s_info_win, &r, t, true, 0, 0, 1, SP_CTRL_PUSH_BUTTON, 2);

    LabPString(t, "Fit");
    SetRect(&r, 82, 134, 146, 154);
    s_btn_fit = NewControl(s_info_win, &r, t, true, 0, 0, 1, SP_CTRL_PUSH_BUTTON, 3);

    LabPString(t, "Refresh");
    SetRect(&r, 10, 134, 92, 154);
    s_btn_hist = NewControl(s_info_win, &r, t, false, 0, 0, 1, SP_CTRL_PUSH_BUTTON, 4);

    if (layout->info_default_vis) ShowWindow(s_info_win);
    return 1;
}

void sp_info_ui_dispose_mac(void)
{
    if (s_info_win) {
        KillControls(s_info_win);
        DisposeWindow(s_info_win);
        s_info_win = NULL;
    }
    s_zoom_slider = NULL;
    s_btn_100 = NULL;
    s_btn_fit = NULL;
    s_btn_hist = NULL;
    s_map_gw = NULL;
    s_map_w = 0;
    s_map_h = 0;
    s_map_rev = 0u;
}

void sp_info_ui_show_mac(int visible)
{
    if (!s_info_win) return;
    if (visible) { ShowWindow(s_info_win); BringToFront(s_info_win); }
    else HideWindow(s_info_win);
}

void sp_info_ui_sync_mac(const SpAppState *st)
{
    GrafPtr saved_port;
    RGBColor saved_bg;
    int tab;
    if (!s_info_win || !st) return;
    GetPort(&saved_port);
    SetPort(s_info_win);
    theme_bg_push(&saved_bg);
    tab = (int)st->dock_active_tab[SP_DOCK_NAV];
    if (s_zoom_slider) {
        if (tab == 0) ShowControl(s_zoom_slider);
        else HideControl(s_zoom_slider);
        SetControlValue(s_zoom_slider, (short)sp_info_zoom_to_slider(st->zoom_pct));
    }
    if (s_btn_100) {
        if (tab == 0) ShowControl(s_btn_100);
        else HideControl(s_btn_100);
    }
    if (s_btn_fit) {
        if (tab == 0) ShowControl(s_btn_fit);
        else HideControl(s_btn_fit);
    }
    if (s_btn_hist) {
        if (tab == 2) ShowControl(s_btn_hist);
        else HideControl(s_btn_hist);
    }
    theme_bg_pop(&saved_bg);
    SetPort(saved_port);
}

void sp_info_ui_refresh_mac(const SpAppState *st)
{
    Rect r;
    GrafPtr saved;
    if (!s_info_win) return;
    if (st) sp_info_ui_sync_mac(st);
    GetPort(&saved);
    SetPort(s_info_win);
    SetRect(&r, 0, 0, SP_INFO_PALETTE_W, SP_INFO_PALETTE_H);
    InvalRect(&r);
    SetPort(saved);
}

static void draw_minimap(const SpAppState *st, unsigned long bg)
{
    Rect frame_r;
    bevel(kIMapX - 2, kIMapY - 2, kIMapW + 4, kIMapH + 4, bg, 1);
    SetRect(&frame_r, kIMapX, kIMapY, (short)(kIMapX + kIMapW), (short)(kIMapY + kIMapH));
    boxFill(kIMapX, kIMapY, kIMapW, kIMapH, 0xE8E8E8u);
    if (s_map_gw && s_map_w > 0 && s_map_h > 0) {
        PixMapHandle pm = GetGWorldPixMap(s_map_gw);
        if (pm && LockPixels(pm)) {
            CGrafPtr saved;
            GDHandle dev;
            RGBColor fgc, bgc;
            Rect src, dst;
            int dw = s_map_w, dh = s_map_h;
            int ox = kIMapX + (kIMapW - dw) / 2;
            int oy = kIMapY + (kIMapH - dh) / 2;
            SetRect(&src, 0, 0, (short)dw, (short)dh);
            SetRect(&dst, (short)ox, (short)oy, (short)(ox + dw), (short)(oy + dh));
            GetGWorld(&saved, &dev);
            GetForeColor(&fgc);
            GetBackColor(&bgc);
            /* Always reset ForeColor/BackColor around CopyBits to avoid tinting. */
            ForeColor(blackColor);
            BackColor(whiteColor);
            CopyBits(&((GrafPtr)s_map_gw)->portBits,
                     &((GrafPtr)saved)->portBits,
                     &src, &dst, srcCopy, NULL);
            RGBForeColor(&fgc);
            RGBBackColor(&bgc);
            UnlockPixels(pm);
        }
    }
    /* Draggable red viewport indicator rect over the minimap. */
    if (st->doc_loaded && st->doc_w > 0u && st->doc_h > 0u) {
        int z = (st->zoom_pct > 0) ? st->zoom_pct : 100;
        int vw = (int)((uint32_t)kIMapW * 100u / (uint32_t)z);
        int vh = (int)((uint32_t)kIMapH * 100u / (uint32_t)z);
        int vx, vy;
        Rect vr;
        if (vw > kIMapW) vw = kIMapW;
        if (vh > kIMapH) vh = kIMapH;
        if (vw < 8) vw = 8;
        if (vh < 8) vh = 8;
        vx = kIMapX + (int)((int64_t)st->pan_x * (kIMapW - vw) / (int64_t)(st->doc_w > 0u ? st->doc_w : 1u));
        vy = kIMapY + (int)((int64_t)st->pan_y * (kIMapH - vh) / (int64_t)(st->doc_h > 0u ? st->doc_h : 1u));
        if (vx < kIMapX) vx = kIMapX;
        if (vy < kIMapY) vy = kIMapY;
        if (vx + vw > kIMapX + kIMapW) vx = kIMapX + kIMapW - vw;
        if (vy + vh > kIMapY + kIMapH) vy = kIMapY + kIMapH - vh;
        SetRect(&vr, (short)vx, (short)vy, (short)(vx + vw), (short)(vy + vh));
        color(0xCC2222u);
        FrameRect(&vr);
        color(LabText());
    }
    (void)frame_r;
}

static void draw_histogram_tab(unsigned long bg, unsigned long fg)
{
    int bx = 10, by = 28, bw = SP_INFO_PALETTE_W - 20, bh = 96;
    bevel(bx, by, bw, bh, paper, 1);
    color(fg);
    if (!s_hist_valid) {
        font(9, normal, shade);
        clipped(bx + 10, by + 44, bw - 20, "No histogram yet.");
        clipped(bx + 10, by + 58, bw - 20, "Click Refresh below.");
        return;
    }
    {
        uint64_t max_v = 1u;
        int i;
        for (i = 0; i < 256; ++i) {
            if (s_hist.luma[i] > max_v) max_v = s_hist.luma[i];
        }
        color(0x3066AAu);
        for (i = 0; i < bw - 4; ++i) {
            int bi = (i * 256) / (bw - 4);
            int hh = (int)(s_hist.luma[bi] * (uint64_t)(bh - 8) / max_v);
            if (hh > 0) {
                MoveTo((short)(bx + 2 + i), (short)(by + bh - 2));
                LineTo((short)(bx + 2 + i), (short)(by + bh - 2 - hh));
            }
        }
        color(fg);
    }
    (void)bg;
}

void sp_info_ui_paint_mac(const SpAppState *st)
{
    unsigned long bg = LabSurface();
    unsigned long fg = LabText();
    char buf[80];
    Rect clip_r;
    RgnHandle saved_clip;
    int tab;

    if (!s_info_win || !st) return;
    tab = (int)st->dock_active_tab[SP_DOCK_NAV];
    saved_clip = NewRgn();
    if (saved_clip) GetClip(saved_clip);
    SetRect(&clip_r, 0, 0, SP_INFO_PALETTE_W, SP_INFO_PALETTE_H);
    ClipRect(&clip_r);

    boxFill(0, 0, SP_INFO_PALETTE_W, SP_INFO_PALETTE_H, bg);
    draw_info_tabs(tab, bg, fg);

    if (tab == 0) {
        draw_minimap(st, bg);
        font(9, bold, fg);
        label(10, 102, "Zoom");
        font(9, normal, fg);
        snprintf(buf, sizeof(buf), "%d%%", st->zoom_pct);
        label(152, 120, buf);
    } else if (tab == 1) {
        font(9, normal, fg);
        sp_info_format_cursor(st, buf, sizeof(buf));
        clipped(10, 42, SP_INFO_PALETTE_W - 20, buf);

        if (st->has_sample) {
            unsigned long scol = ((unsigned long)st->sample_rgba[0] << 16) |
                                 ((unsigned long)st->sample_rgba[1] << 8) |
                                 (unsigned long)st->sample_rgba[2];
            bevel(10, 56, 12, 12, scol, 1);
        } else {
            bevel(10, 56, 12, 12, bg, 1);
        }
        /* bevel(..., 1) leaves RGBForeColor set to paper (white); restore LabText() before clipped(). */
        color(fg);
        sp_info_format_rgba(st, buf, sizeof(buf));
        clipped(28, 66, SP_INFO_PALETTE_W - 38, buf);

        sp_info_format_sel(st, buf, sizeof(buf));
        clipped(10, 92, SP_INFO_PALETTE_W - 20, buf);

        sp_info_format_doc(st, buf, sizeof(buf));
        clipped(10, 118, SP_INFO_PALETTE_W - 20, buf);

        snprintf(buf, sizeof(buf), "Zoom: %d%%  Layers: %u",
                 st->zoom_pct, (unsigned)st->layer_count);
        clipped(10, 144, SP_INFO_PALETTE_W - 20, buf);
    } else {
        draw_histogram_tab(bg, fg);
    }

    {
        RGBColor saved_bg;
        theme_bg_push(&saved_bg);
        DrawControls(s_info_win);
        theme_bg_pop(&saved_bg);
    }
    if (saved_clip) {
        SetClip(saved_clip);
        DisposeRgn(saved_clip);
    }
}

void sp_info_ui_click_mac(SpAppState *st, Point local,
                          SpInfoCmdFn on_cmd, SpInfoZoomFn on_zoom,
                          void *user)
{
    ControlHandle ctrl = NULL;
    if (!s_info_win || !st) return;
    SetPort(s_info_win);

    if (local.v >= 0 && local.v < kITabH) {
        int tw = SP_INFO_PALETTE_W / 3;
        int new_tab = local.h / tw;
        if (new_tab < 0) new_tab = 0;
        if (new_tab > 2) new_tab = 2;
        if (sp_state_set_dock_tab(st, SP_DOCK_NAV, (uint32_t)new_tab)) {
            sp_info_ui_refresh_mac(st);
        }
        return;
    }

    if (st->dock_active_tab[SP_DOCK_NAV] == 0u && s_pan_cb &&
        local.h >= kIMapX && local.h < kIMapX + kIMapW &&
        local.v >= kIMapY && local.v < kIMapY + kIMapH &&
        st->doc_loaded && st->doc_w > 0u && st->doc_h > 0u) {
        Point cur = local;
        int last_px = -1, last_py = -1;
        do {
            int px = (int)((int64_t)(cur.h - kIMapX) * (int64_t)st->doc_w / (int64_t)kIMapW);
            int py = (int)((int64_t)(cur.v - kIMapY) * (int64_t)st->doc_h / (int64_t)kIMapH);
            if (px < 0) px = 0;
            if (py < 0) py = 0;
            if ((uint32_t)px > st->doc_w) px = (int)st->doc_w;
            if ((uint32_t)py > st->doc_h) py = (int)st->doc_h;
            if (px != last_px || py != last_py) {
                last_px = px;
                last_py = py;
                s_pan_cb(s_pan_user, px, py);
            }
            if (!StillDown()) break;
            GetMouse(&cur);
        } while (1);
        return;
    }

    if (FindControl(local, s_info_win, &ctrl) && ctrl) {
        long ref = GetControlReference(ctrl);
        RGBColor saved_bg;
        short hit_part;
        theme_bg_push(&saved_bg);
        hit_part = TrackControl(ctrl, local, NULL);
        theme_bg_pop(&saved_bg);
        if (!hit_part) return;
        if (ref == 1) {
            int z = sp_info_slider_to_zoom((int)GetControlValue(ctrl));
            if (on_zoom) on_zoom(user, z);
        } else if (ref == 2) {
            if (on_cmd) on_cmd(user, SP_CMD_ZOOM_ACTUAL);
        } else if (ref == 3) {
            if (on_cmd) on_cmd(user, SP_CMD_ZOOM_FIT);
        } else if (ref == 4) {
            if (on_cmd) on_cmd(user, SP_CMD_DOC_HISTOGRAM);
        }
    }
}

#endif /* !SP_HOST_TEST */
