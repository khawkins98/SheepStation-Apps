#include "shui_dialog.h"

#include <stdio.h>
#include <string.h>

/*
 * SheepHybridUI 1.0 declarative modal dialog engine, 2D HSB color picker,
 * sidebar/tabbed section switcher, universal dialog widgets, and generic
 * fixed-point JSON parameter serializer.
 *
 * Pure C11, zero heap allocations, zero libm dependency, Retro68-safe.
 * Zero %f/%g/%e/%lld/%llu/%zu format specifiers in snprintf.
 */

static int i_clamp(int v, int lo, int hi)
{
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static double d_sqrt_newton(double x)
{
    double g;
    int i;
    if (x <= 0.0) return 0.0;
    g = (x >= 1.0) ? x : 1.0;
    for (i = 0; i < 24; ++i) {
        g = 0.5 * (g + x / g);
    }
    return g;
}

/* ========================================================================= */
/* 1. Declarative Modal Layout Geometry                                      */
/* ========================================================================= */

static ShuiRect empty_rect(void)
{
    ShuiRect r;
    r.x = 0;
    r.y = 0;
    r.w = 0;
    r.h = 0;
    return r;
}

static ShuiRect make_rect(int x, int y, int w, int h)
{
    ShuiRect r;
    r.x = (int16_t)x;
    r.y = (int16_t)y;
    r.w = (int16_t)(w > 0 ? w : 0);
    r.h = (int16_t)(h > 0 ? h : 0);
    return r;
}

void shui_dialog_compute_layout(
    ShuiDialogLayout layout,
    const ShuiDialogLayoutOpts *opts,
    ShuiDialogLayoutRects *out)
{
    int sw = 640, sh = 480;
    int req_w = 460, req_h = 320;
    int has_preview = 0, has_reset = 0;
    int req_sidebar_w = SHUI_DIALOG_SIDEBAR_W;
    int req_preview_w = 200;
    int max_w, max_h, win_w, win_h, win_x, win_y;
    int pad = SHUI_DIALOG_PAD;
    int footer_y, footer_h = SHUI_DIALOG_FOOTER_H;
    int content_y, content_h;
    int body_x, body_r;
    int btn_y, btn_h = 22, gap = 6;
    int ok_w = 60, cancel_w = 64, reset_w = 52;
    int right_edge, chk_max_w;

    if (!out) return;
    memset(out, 0, sizeof(*out));

    if (opts) {
        if (opts->screen_w > 0) sw = opts->screen_w;
        if (opts->screen_h > 0) sh = opts->screen_h;
        if (opts->req_w > 0) req_w = opts->req_w;
        if (opts->req_h > 0) req_h = opts->req_h;
        has_preview = opts->has_preview ? 1 : 0;
        has_reset = opts->has_reset ? 1 : 0;
        if (opts->sidebar_w > 0) req_sidebar_w = opts->sidebar_w;
        if (opts->preview_w > 0) req_preview_w = opts->preview_w;
    }

    if (layout == SHUI_DLG_STUDIO) {
        has_preview = 1;
    }

    max_w = sw - 16;
    if (max_w > SHUI_DIALOG_MAX_W) max_w = SHUI_DIALOG_MAX_W;
    if (max_w < SHUI_DIALOG_MIN_W) max_w = SHUI_DIALOG_MIN_W;

    max_h = sh - 50; /* 42px menu/title bar + 8px bottom margin */
    if (max_h > SHUI_DIALOG_MAX_H) max_h = SHUI_DIALOG_MAX_H;
    if (max_h < SHUI_DIALOG_MIN_H) max_h = SHUI_DIALOG_MIN_H;

    win_w = i_clamp(req_w, SHUI_DIALOG_MIN_W, max_w);
    win_h = i_clamp(req_h, SHUI_DIALOG_MIN_H, max_h);

    win_x = (sw - win_w) / 2;
    win_y = (sh - win_h + 24) / 2;
    if (win_y < 42) win_y = 42;
    if (win_y + win_h > sh - 8) win_y = sh - 8 - win_h;
    if (win_x < 0) win_x = 0;
    if (win_y < 0) win_y = 0;

    out->window = make_rect(win_x, win_y, win_w, win_h);

    /* Footer bar strictly inside bottom edge of window. */
    footer_y = win_h - footer_h;
    out->footer = make_rect(0, footer_y, win_w, footer_h);

    btn_y = footer_y + (footer_h - btn_h) / 2;
    right_edge = win_w - pad;

    if (win_w < 280) {
        ok_w = 50;
        cancel_w = 54;
        reset_w = 46;
        gap = 4;
    }

    out->ok_btn = make_rect(right_edge - ok_w, btn_y, ok_w, btn_h);
    right_edge = (int)out->ok_btn.x - gap;

    out->cancel_btn = make_rect(right_edge - cancel_w, btn_y, cancel_w, btn_h);
    right_edge = (int)out->cancel_btn.x - gap;

    if (has_reset && right_edge - pad >= reset_w) {
        out->reset_btn = make_rect(right_edge - reset_w, btn_y, reset_w, btn_h);
        right_edge = (int)out->reset_btn.x - gap;
    } else {
        out->reset_btn = empty_rect();
    }

    chk_max_w = right_edge - pad;
    if (has_preview && chk_max_w >= 48) {
        int chk_w = (chk_max_w < 78) ? chk_max_w : 78;
        out->preview_chk = make_rect(pad, btn_y + 1, chk_w, 20);
    } else {
        out->preview_chk = empty_rect();
    }

    /* Content region above footer. */
    content_y = pad;
    content_h = footer_y - pad - 8;
    if (content_h < 40) content_h = 40;

    body_x = pad;
    body_r = win_w - pad;

    out->sidebar = empty_rect();
    out->tabs = empty_rect();
    out->preview = empty_rect();

    if (layout == SHUI_DLG_SIDEBAR) {
        int sb_w = i_clamp(req_sidebar_w, 90, 180);
        int max_sb_w = (body_r - body_x) - 100;
        if (sb_w > max_sb_w) sb_w = max_sb_w;
        if (sb_w < 48) sb_w = 48;
        out->sidebar = make_rect(body_x, content_y, sb_w, content_h);
        body_x = (int)out->sidebar.x + (int)out->sidebar.w + 8;
    } else if (layout == SHUI_DLG_TABS) {
        out->tabs = make_rect(body_x, content_y, body_r - body_x, SHUI_DIALOG_TABS_H);
        content_y += SHUI_DIALOG_TABS_H + 8;
        content_h -= SHUI_DIALOG_TABS_H + 8;
        if (content_h < 24) content_h = 24;
    }

    if (has_preview) {
        int max_pw = (body_r - body_x) / 2;
        int pw = req_preview_w;
        int ph;
        if (max_pw > SHUI_LIVE_CANVAS_MAX_DIM) max_pw = SHUI_LIVE_CANVAS_MAX_DIM;
        if (pw > max_pw) pw = max_pw;
        if (pw > SHUI_LIVE_CANVAS_MAX_DIM) pw = SHUI_LIVE_CANVAS_MAX_DIM;
        if (pw < 32) pw = 32;

        ph = content_h;
        if (ph > SHUI_LIVE_CANVAS_MAX_DIM) ph = SHUI_LIVE_CANVAS_MAX_DIM;
        if (ph < 24) ph = 24;

        out->preview = make_rect(
            body_r - pw,
            content_y + (content_h - ph) / 2,
            pw,
            ph);
        body_r = (int)out->preview.x - 8;
    }

    if (body_r < body_x) body_r = body_x;
    out->body = make_rect(body_x, content_y, body_r - body_x, content_h);
}

/* ========================================================================= */
/* 2. Sidebar / Tabbed Section Switcher                                      */
/* ========================================================================= */

void shui_dialog_state_init(
    ShuiDialogState *st,
    ShuiDialogLayout layout,
    const ShuiDialogLayoutOpts *opts)
{
    if (!st) return;
    memset(st, 0, sizeof(*st));
    st->layout = layout;
    st->row_height = 22;
    st->checkbox_col_w = 20;
    st->preview_enabled = (opts && opts->has_preview) ? 1 : 0;
    shui_dialog_compute_layout(layout, opts, &st->rects);
}

int shui_dialog_add_section(
    ShuiDialogState *st,
    const char *label_utf8,
    int has_checkbox,
    int enabled)
{
    ShuiDialogSectionItem *sec;
    int idx;
    if (!st || st->section_count >= (int)SHUI_DIALOG_MAX_SECTIONS) return -1;
    idx = st->section_count++;
    sec = &st->sections[idx];
    memset(sec, 0, sizeof(*sec));
    shui_utf8_to_macroman(label_utf8 ? label_utf8 : "", sec->label, sizeof(sec->label));
    sec->has_checkbox = has_checkbox ? 1u : 0u;
    sec->enabled = enabled ? 1u : 0u;
    sec->visible = 1u;
    return idx;
}

ShuiRect shui_dialog_sidebar_row_rect(const ShuiDialogState *st, int idx)
{
    int y;
    if (!st || st->layout != SHUI_DLG_SIDEBAR || idx < 0 || idx >= st->section_count) {
        return empty_rect();
    }
    if (st->rects.sidebar.w <= 0 || st->rects.sidebar.h <= 0) {
        return empty_rect();
    }
    y = (int)st->rects.sidebar.y + idx * st->row_height;
    if (y + st->row_height > (int)st->rects.sidebar.y + (int)st->rects.sidebar.h) {
        return empty_rect();
    }
    return make_rect(
        st->rects.sidebar.x,
        y,
        st->rects.sidebar.w,
        st->row_height);
}

ShuiRect shui_dialog_sidebar_checkbox_rect(const ShuiDialogState *st, int idx)
{
    ShuiRect row;
    int sz = 12;
    if (!st || idx < 0 || idx >= st->section_count) return empty_rect();
    if (!st->sections[idx].has_checkbox) return empty_rect();
    row = shui_dialog_sidebar_row_rect(st, idx);
    if (row.w <= 0 || row.h <= 0) return empty_rect();
    return make_rect(
        (int)row.x + 4,
        (int)row.y + ((int)row.h - sz) / 2,
        sz,
        sz);
}

int shui_dialog_sidebar_hit(
    const ShuiDialogState *st,
    int x,
    int y,
    int *out_is_checkbox)
{
    int i;
    if (out_is_checkbox) *out_is_checkbox = 0;
    if (!st || st->layout != SHUI_DLG_SIDEBAR) return -1;
    for (i = 0; i < st->section_count; ++i) {
        ShuiRect row = shui_dialog_sidebar_row_rect(st, i);
        if (row.w <= 0 || row.h <= 0) continue;
        if (shui_rect_contains(row, x, y)) {
            if (st->sections[i].has_checkbox) {
                ShuiRect cb_col = make_rect(row.x, row.y, st->checkbox_col_w, row.h);
                if (shui_rect_contains(cb_col, x, y)) {
                    if (out_is_checkbox) *out_is_checkbox = 1;
                }
            }
            return i;
        }
    }
    return -1;
}

ShuiRect shui_dialog_tab_rect(const ShuiDialogState *st, int idx)
{
    int total_w, tab_w, x, w;
    if (!st || st->layout != SHUI_DLG_TABS || st->section_count <= 0) {
        return empty_rect();
    }
    if (idx < 0 || idx >= st->section_count) return empty_rect();
    total_w = (int)st->rects.tabs.w;
    if (total_w <= 0 || st->rects.tabs.h <= 0) return empty_rect();
    tab_w = total_w / st->section_count;
    if (tab_w < 16) tab_w = 16;
    x = (int)st->rects.tabs.x + idx * tab_w;
    if (x >= (int)st->rects.tabs.x + total_w) return empty_rect();
    w = (idx == st->section_count - 1)
        ? ((int)st->rects.tabs.x + total_w - x)
        : tab_w;
    if (w > (int)st->rects.tabs.x + total_w - x) {
        w = (int)st->rects.tabs.x + total_w - x;
    }
    if (w <= 0) return empty_rect();
    return make_rect(x, st->rects.tabs.y, w, st->rects.tabs.h);
}

int shui_dialog_tab_hit(const ShuiDialogState *st, int x, int y)
{
    int i;
    if (!st || st->layout != SHUI_DLG_TABS) return -1;
    for (i = 0; i < st->section_count; ++i) {
        ShuiRect tr = shui_dialog_tab_rect(st, i);
        if (tr.w > 0 && shui_rect_contains(tr, x, y)) {
            return i;
        }
    }
    return -1;
}

int shui_dialog_set_active_section(ShuiDialogState *st, int idx)
{
    if (!st || idx < 0 || idx >= st->section_count) return 0;
    st->active_section = idx;
    return 1;
}

int shui_dialog_toggle_section_enabled(ShuiDialogState *st, int idx)
{
    if (!st || idx < 0 || idx >= st->section_count) return 0;
    if (!st->sections[idx].has_checkbox) return 0;
    st->sections[idx].enabled = st->sections[idx].enabled ? 0u : 1u;
    return 1;
}

/* ========================================================================= */
/* 3. 2D HSB Color Picker (pure integer math, zero libm)                     */
/* ========================================================================= */

static int wrap_hue_360(int h_deg)
{
    h_deg %= 360;
    if (h_deg < 0) h_deg += 360;
    return h_deg;
}

void shui_hsb_to_rgb(int h_deg, int s_pct, int b_pct, uint8_t rgb[3])
{
    int h, s, b, hi, c, m, sector, rem, x_up, x_dn;
    int r = 0, g = 0, bl = 0;
    if (!rgb) return;

    h = wrap_hue_360(h_deg);
    s = i_clamp(s_pct, 0, 100);
    b = i_clamp(b_pct, 0, 100);

    hi = b * 100;             /* 0..10000 */
    c = b * s;                /* 0..10000 */
    m = hi - c;               /* 0..10000 */
    sector = h / 60;          /* 0..5 */
    rem = h % 60;             /* 0..59 */
    x_up = m + (c * rem + 30) / 60;
    x_dn = m + (c * (60 - rem) + 30) / 60;

    switch (sector) {
    case 0: r = hi;   g = x_up; bl = m;    break;
    case 1: r = x_dn; g = hi;   bl = m;    break;
    case 2: r = m;    g = hi;   bl = x_up; break;
    case 3: r = m;    g = x_dn; bl = hi;   break;
    case 4: r = x_up; g = m;    bl = hi;   break;
    default: r = hi;  g = m;    bl = x_dn; break;
    }

    rgb[0] = (uint8_t)i_clamp((r * 255 + 5000) / 10000, 0, 255);
    rgb[1] = (uint8_t)i_clamp((g * 255 + 5000) / 10000, 0, 255);
    rgb[2] = (uint8_t)i_clamp((bl * 255 + 5000) / 10000, 0, 255);
}

void shui_rgb_to_hsb(const uint8_t rgb[3], int *h_deg, int *s_pct, int *b_pct)
{
    int r, g, bl, max_c, min_c, d;
    int h = 0, s = 0, b;

    if (!rgb) {
        if (h_deg) *h_deg = 0;
        if (s_pct) *s_pct = 0;
        if (b_pct) *b_pct = 0;
        return;
    }

    r = (int)rgb[0];
    g = (int)rgb[1];
    bl = (int)rgb[2];

    max_c = r;
    if (g > max_c) max_c = g;
    if (bl > max_c) max_c = bl;

    min_c = r;
    if (g < min_c) min_c = g;
    if (bl < min_c) min_c = bl;

    d = max_c - min_c;
    b = (max_c * 100 + 127) / 255;

    if (max_c > 0) {
        s = (d * 100 + max_c / 2) / max_c;
    }

    if (d > 0) {
        int num;
        if (max_c == r) {
            num = (g - bl) * 60;
            if (num < 0) num += 360 * d;
        } else if (max_c == g) {
            num = 120 * d + (bl - r) * 60;
        } else {
            num = 240 * d + (r - g) * 60;
        }
        h = (num + d / 2) / d;
        if (h >= 360) h -= 360;
        if (h < 0) h += 360;
    }

    if (h_deg) *h_deg = h;
    if (s_pct) *s_pct = i_clamp(s, 0, 100);
    if (b_pct) *b_pct = i_clamp(b, 0, 100);
}

void shui_cp2d_init(
    ShuiColorPicker2D *cp,
    ShuiRect sv_rect,
    ShuiRect hue_rect,
    ShuiRect old_swatch,
    ShuiRect new_swatch,
    const uint8_t initial_rgb[3])
{
    if (!cp) return;
    memset(cp, 0, sizeof(*cp));
    cp->sv_rect = sv_rect;
    cp->hue_rect = hue_rect;
    cp->old_swatch = old_swatch;
    cp->new_swatch = new_swatch;
    if (initial_rgb) {
        cp->orig_rgb[0] = initial_rgb[0];
        cp->orig_rgb[1] = initial_rgb[1];
        cp->orig_rgb[2] = initial_rgb[2];
        cp->cur_rgb[0] = initial_rgb[0];
        cp->cur_rgb[1] = initial_rgb[1];
        cp->cur_rgb[2] = initial_rgb[2];
    }
    shui_rgb_to_hsb(cp->cur_rgb, &cp->h_deg, &cp->s_pct, &cp->b_pct);
}

int shui_cp2d_hit_sv(
    ShuiRect sv_rect,
    int x,
    int y,
    int *out_s_pct,
    int *out_b_pct)
{
    int inside, rx, ry, span_x, span_y, s, b;
    if (sv_rect.w <= 0 || sv_rect.h <= 0) {
        if (out_s_pct) *out_s_pct = 0;
        if (out_b_pct) *out_b_pct = 0;
        return 0;
    }
    inside = shui_rect_contains(sv_rect, x, y);
    span_x = (sv_rect.w > 1) ? ((int)sv_rect.w - 1) : 1;
    span_y = (sv_rect.h > 1) ? ((int)sv_rect.h - 1) : 1;
    rx = i_clamp(x - (int)sv_rect.x, 0, span_x);
    ry = i_clamp(y - (int)sv_rect.y, 0, span_y);
    s = (rx * 100 + span_x / 2) / span_x;
    b = 100 - (ry * 100 + span_y / 2) / span_y;
    if (out_s_pct) *out_s_pct = i_clamp(s, 0, 100);
    if (out_b_pct) *out_b_pct = i_clamp(b, 0, 100);
    return inside;
}

int shui_cp2d_hit_hue(
    ShuiRect hue_rect,
    int x,
    int y,
    int *out_h_deg)
{
    int inside, ry, span_y, h;
    if (hue_rect.w <= 0 || hue_rect.h <= 0) {
        if (out_h_deg) *out_h_deg = 0;
        return 0;
    }
    inside = shui_rect_contains(hue_rect, x, y);
    span_y = (hue_rect.h > 1) ? ((int)hue_rect.h - 1) : 1;
    ry = i_clamp(y - (int)hue_rect.y, 0, span_y);
    h = (ry * 359 + span_y / 2) / span_y;
    if (out_h_deg) *out_h_deg = i_clamp(h, 0, 359);
    return inside;
}

void shui_cp2d_set_sv(ShuiColorPicker2D *cp, int s_pct, int b_pct)
{
    if (!cp) return;
    cp->s_pct = i_clamp(s_pct, 0, 100);
    cp->b_pct = i_clamp(b_pct, 0, 100);
    shui_hsb_to_rgb(cp->h_deg, cp->s_pct, cp->b_pct, cp->cur_rgb);
}

void shui_cp2d_set_hue(ShuiColorPicker2D *cp, int h_deg)
{
    if (!cp) return;
    cp->h_deg = wrap_hue_360(h_deg);
    shui_hsb_to_rgb(cp->h_deg, cp->s_pct, cp->b_pct, cp->cur_rgb);
}

void shui_cp2d_revert(ShuiColorPicker2D *cp)
{
    if (!cp) return;
    cp->cur_rgb[0] = cp->orig_rgb[0];
    cp->cur_rgb[1] = cp->orig_rgb[1];
    cp->cur_rgb[2] = cp->orig_rgb[2];
    shui_rgb_to_hsb(cp->cur_rgb, &cp->h_deg, &cp->s_pct, &cp->b_pct);
}

/* ========================================================================= */
/* 4a. anchor_grid (3x3 cell hit-test 0..8, directional arrow vector)        */
/* ========================================================================= */

ShuiRect shui_anchor_grid_cell_rect(ShuiRect grid_rect, int cell_idx)
{
    int col, row, cw, ch, x, y, w, h;
    if (cell_idx < 0 || cell_idx >= 9 || grid_rect.w <= 0 || grid_rect.h <= 0) {
        return empty_rect();
    }
    col = cell_idx % 3;
    row = cell_idx / 3;
    cw = (int)grid_rect.w / 3;
    ch = (int)grid_rect.h / 3;
    x = (int)grid_rect.x + col * cw;
    y = (int)grid_rect.y + row * ch;
    w = (col == 2) ? ((int)grid_rect.x + (int)grid_rect.w - x) : cw;
    h = (row == 2) ? ((int)grid_rect.y + (int)grid_rect.h - y) : ch;
    return make_rect(x, y, w, h);
}

int shui_anchor_grid_hit(ShuiRect grid_rect, int x, int y)
{
    int i;
    for (i = 0; i < 9; ++i) {
        ShuiRect cr = shui_anchor_grid_cell_rect(grid_rect, i);
        if (cr.w > 0 && shui_rect_contains(cr, x, y)) {
            return i;
        }
    }
    return -1;
}

int shui_anchor_grid_arrow_vec(
    int active_cell,
    int cell_idx,
    int *out_dx,
    int *out_dy)
{
    int ar, ac, cr, cc, dr, dc;
    if (out_dx) *out_dx = 0;
    if (out_dy) *out_dy = 0;
    if (active_cell < 0 || active_cell >= 9 || cell_idx < 0 || cell_idx >= 9) {
        return 0;
    }
    if (active_cell == cell_idx) return 0;
    ar = active_cell / 3;
    ac = active_cell % 3;
    cr = cell_idx / 3;
    cc = cell_idx % 3;
    dr = cr - ar;
    dc = cc - ac;
    if (dr < -1 || dr > 1 || dc < -1 || dc > 1) return 0;
    if (out_dx) *out_dx = dc;
    if (out_dy) *out_dy = dr;
    return 1;
}

/* ========================================================================= */
/* 4b. curve_spline (<= 16 sorted points, monotonic clamped cubic / linear)  */
/* ========================================================================= */

void shui_curve_rebuild_lut(ShuiCurveSpline *cs)
{
    int i, k, n;
    double delta[SHUI_CURVE_MAX_POINTS];
    double m[SHUI_CURVE_MAX_POINTS];

    if (!cs) return;
    n = cs->count;
    if (n > (int)SHUI_CURVE_MAX_POINTS) n = (int)SHUI_CURVE_MAX_POINTS;
    if (n <= 0) {
        for (i = 0; i < 256; ++i) cs->lut[i] = (uint8_t)i;
        return;
    }
    if (n == 1) {
        for (i = 0; i < 256; ++i) cs->lut[i] = cs->pts[0].y;
        return;
    }

    if (cs->linear_mode || n == 2) {
        for (i = 0; i < 256; ++i) {
            if (i <= (int)cs->pts[0].x) {
                cs->lut[i] = cs->pts[0].y;
            } else if (i >= (int)cs->pts[n - 1].x) {
                cs->lut[i] = cs->pts[n - 1].y;
            } else {
                for (k = 0; k < n - 1; ++k) {
                    int x0 = (int)cs->pts[k].x;
                    int x1 = (int)cs->pts[k + 1].x;
                    if (i >= x0 && i <= x1) {
                        int dx = x1 - x0;
                        int y0 = (int)cs->pts[k].y;
                        int y1 = (int)cs->pts[k + 1].y;
                        int val = (dx > 0)
                            ? (y0 + ((y1 - y0) * (i - x0) + (dx / 2)) / dx)
                            : y0;
                        cs->lut[i] = (uint8_t)i_clamp(val, 0, 255);
                        break;
                    }
                }
            }
        }
        return;
    }

    /* Fritsch-Carlson monotone cubic Hermite spline. */
    for (k = 0; k < n - 1; ++k) {
        double dx = (double)((int)cs->pts[k + 1].x - (int)cs->pts[k].x);
        double dy = (double)((int)cs->pts[k + 1].y - (int)cs->pts[k].y);
        delta[k] = (dx > 0.0) ? (dy / dx) : 0.0;
    }

    m[0] = delta[0];
    m[n - 1] = delta[n - 2];
    for (k = 1; k < n - 1; ++k) {
        if (delta[k - 1] * delta[k] <= 0.0) {
            m[k] = 0.0;
        } else {
            m[k] = 0.5 * (delta[k - 1] + delta[k]);
        }
    }

    for (k = 0; k < n - 1; ++k) {
        if (delta[k] == 0.0) {
            m[k] = 0.0;
            m[k + 1] = 0.0;
        } else {
            double a = m[k] / delta[k];
            double b = m[k + 1] / delta[k];
            double s2 = a * a + b * b;
            if (s2 > 9.0) {
                double tau = 3.0 / d_sqrt_newton(s2);
                m[k] = tau * a * delta[k];
                m[k + 1] = tau * b * delta[k];
            }
        }
    }

    for (i = 0; i < 256; ++i) {
        if (i <= (int)cs->pts[0].x) {
            cs->lut[i] = cs->pts[0].y;
        } else if (i >= (int)cs->pts[n - 1].x) {
            cs->lut[i] = cs->pts[n - 1].y;
        } else {
            for (k = 0; k < n - 1; ++k) {
                int x0 = (int)cs->pts[k].x;
                int x1 = (int)cs->pts[k + 1].x;
                if (i >= x0 && i <= x1) {
                    double h = (double)(x1 - x0);
                    double t = (h > 0.0) ? ((double)(i - x0) / h) : 0.0;
                    double t2 = t * t;
                    double t3 = t2 * t;
                    double h00 = 2.0 * t3 - 3.0 * t2 + 1.0;
                    double h10 = t3 - 2.0 * t2 + t;
                    double h01 = -2.0 * t3 + 3.0 * t2;
                    double h11 = t3 - t2;
                    double y = h00 * (double)cs->pts[k].y +
                               h10 * h * m[k] +
                               h01 * (double)cs->pts[k + 1].y +
                               h11 * h * m[k + 1];
                    int yi = (int)(y >= 0.0 ? (y + 0.5) : (y - 0.5));
                    cs->lut[i] = (uint8_t)i_clamp(yi, 0, 255);
                    break;
                }
            }
        }
    }
}

void shui_curve_init(ShuiCurveSpline *cs)
{
    if (!cs) return;
    memset(cs, 0, sizeof(*cs));
    cs->count = 2;
    cs->pts[0].x = 0u;
    cs->pts[0].y = 0u;
    cs->pts[1].x = 255u;
    cs->pts[1].y = 255u;
    shui_curve_rebuild_lut(cs);
}

int shui_curve_add_point(ShuiCurveSpline *cs, int x, int y)
{
    int i, ins;
    uint8_t cx, cy;
    if (!cs) return -1;
    cx = (uint8_t)i_clamp(x, 0, 255);
    cy = (uint8_t)i_clamp(y, 0, 255);

    /* Update existing point if exact X already exists. */
    for (i = 0; i < cs->count; ++i) {
        if (cs->pts[i].x == cx) {
            cs->pts[i].y = cy;
            shui_curve_rebuild_lut(cs);
            return i;
        }
    }

    if (cs->count >= (int)SHUI_CURVE_MAX_POINTS) return -1;

    ins = 0;
    while (ins < cs->count && cs->pts[ins].x < cx) {
        ins++;
    }
    for (i = cs->count; i > ins; --i) {
        cs->pts[i] = cs->pts[i - 1];
    }
    cs->pts[ins].x = cx;
    cs->pts[ins].y = cy;
    cs->count++;
    shui_curve_rebuild_lut(cs);
    return ins;
}

int shui_curve_remove_point(ShuiCurveSpline *cs, int idx)
{
    int i;
    if (!cs || cs->count <= 2) return 0;
    if (idx <= 0 || idx >= cs->count - 1) return 0; /* Keep endpoints. */
    for (i = idx; i < cs->count - 1; ++i) {
        cs->pts[i] = cs->pts[i + 1];
    }
    cs->count--;
    shui_curve_rebuild_lut(cs);
    return 1;
}

int shui_curve_move_point(ShuiCurveSpline *cs, int idx, int x, int y)
{
    int lo_x, hi_x;
    if (!cs || idx < 0 || idx >= cs->count) return 0;
    lo_x = (idx == 0) ? 0 : ((int)cs->pts[idx - 1].x + 1);
    hi_x = (idx == cs->count - 1) ? 255 : ((int)cs->pts[idx + 1].x - 1);
    if (lo_x > hi_x) lo_x = hi_x;
    cs->pts[idx].x = (uint8_t)i_clamp(x, lo_x, hi_x);
    cs->pts[idx].y = (uint8_t)i_clamp(y, 0, 255);
    shui_curve_rebuild_lut(cs);
    return 1;
}

int shui_curve_hit_point(
    const ShuiCurveSpline *cs,
    ShuiRect box,
    int x,
    int y,
    int tol)
{
    int i, best = -1, best_d2;
    if (!cs || box.w <= 1 || box.h <= 1) return -1;
    if (tol < 2) tol = 2;
    best_d2 = tol * tol + 1;

    for (i = 0; i < cs->count; ++i) {
        int px = (int)box.x + ((int)cs->pts[i].x * ((int)box.w - 1) + 127) / 255;
        int py = (int)box.y + ((255 - (int)cs->pts[i].y) * ((int)box.h - 1) + 127) / 255;
        int dx = x - px;
        int dy = y - py;
        int d2 = dx * dx + dy * dy;
        if (d2 < best_d2) {
            best_d2 = d2;
            best = i;
        }
    }
    return best;
}

uint8_t shui_curve_eval(const ShuiCurveSpline *cs, int x)
{
    if (!cs) return (uint8_t)i_clamp(x, 0, 255);
    return cs->lut[i_clamp(x, 0, 255)];
}

/* ========================================================================= */
/* 4c. histogram (256-bin normalization)                                     */
/* ========================================================================= */

int shui_histogram_normalize(
    const uint32_t *bins,
    int bin_count,
    int max_bar_h,
    int *out_heights)
{
    int i;
    uint32_t max_v = 0u;
    if (!bins || !out_heights || bin_count <= 0 || max_bar_h <= 0) return 0;

    for (i = 0; i < bin_count; ++i) {
        if (bins[i] > max_v) max_v = bins[i];
    }
    if (max_v == 0u) {
        for (i = 0; i < bin_count; ++i) out_heights[i] = 0;
        return 0;
    }

    for (i = 0; i < bin_count; ++i) {
        int h;
        /* Reserve +1 in denominator bound so (bins[i]*max_bar_h + max_v/2) cannot wrap uint32_t. */
        if (max_v <= 0xFFFFFFFFu / ((uint32_t)max_bar_h + 1u)) {
            h = (int)((bins[i] * (uint32_t)max_bar_h + max_v / 2u) / max_v);
        } else {
            double scaled = ((double)bins[i] * (double)max_bar_h) / (double)max_v;
            h = (int)(scaled + 0.5);
        }
        out_heights[i] = i_clamp(h, 0, max_bar_h);
    }
    return 1;
}

/* ========================================================================= */
/* 4d. live_canvas (bounded <= 240x240 preview rect + pointer mapping)       */
/* ========================================================================= */

ShuiRect shui_live_canvas_clamp_rect(ShuiRect r)
{
    int w = (int)r.w;
    int h = (int)r.h;
    if (w < 0) w = 0;
    if (h < 0) h = 0;
    if (w > SHUI_LIVE_CANVAS_MAX_DIM) w = SHUI_LIVE_CANVAS_MAX_DIM;
    if (h > SHUI_LIVE_CANVAS_MAX_DIM) h = SHUI_LIVE_CANVAS_MAX_DIM;
    return make_rect(r.x, r.y, w, h);
}

void shui_live_canvas_init(
    ShuiLiveCanvas *lc,
    ShuiRect rect,
    int doc_w,
    int doc_h)
{
    if (!lc) return;
    memset(lc, 0, sizeof(*lc));
    lc->view_rect = shui_live_canvas_clamp_rect(rect);
    lc->doc_w = (doc_w > 0) ? doc_w : 1;
    lc->doc_h = (doc_h > 0) ? doc_h : 1;
}

int shui_live_canvas_map_point(
    const ShuiLiveCanvas *lc,
    int local_x,
    int local_y,
    int *out_norm_x_q1000,
    int *out_norm_y_q1000,
    int *out_doc_x,
    int *out_doc_y)
{
    int inside, span_x, span_y, rx, ry, nx, ny, dx, dy;
    if (!lc || lc->view_rect.w <= 0 || lc->view_rect.h <= 0) {
        if (out_norm_x_q1000) *out_norm_x_q1000 = 0;
        if (out_norm_y_q1000) *out_norm_y_q1000 = 0;
        if (out_doc_x) *out_doc_x = 0;
        if (out_doc_y) *out_doc_y = 0;
        return 0;
    }

    inside = shui_rect_contains(lc->view_rect, local_x, local_y);
    span_x = (lc->view_rect.w > 1) ? ((int)lc->view_rect.w - 1) : 1;
    span_y = (lc->view_rect.h > 1) ? ((int)lc->view_rect.h - 1) : 1;
    rx = i_clamp(local_x - (int)lc->view_rect.x, 0, span_x);
    ry = i_clamp(local_y - (int)lc->view_rect.y, 0, span_y);

    nx = i_clamp((rx * 1000 + span_x / 2) / span_x, 0, 1000);
    ny = i_clamp((ry * 1000 + span_y / 2) / span_y, 0, 1000);

    dx = (lc->doc_w > 1)
        ? i_clamp((nx * (lc->doc_w - 1) + 500) / 1000, 0, lc->doc_w - 1)
        : 0;
    dy = (lc->doc_h > 1)
        ? i_clamp((ny * (lc->doc_h - 1) + 500) / 1000, 0, lc->doc_h - 1)
        : 0;

    if (out_norm_x_q1000) *out_norm_x_q1000 = nx;
    if (out_norm_y_q1000) *out_norm_y_q1000 = ny;
    if (out_doc_x) *out_doc_x = dx;
    if (out_doc_y) *out_doc_y = dy;
    return inside;
}

int shui_live_canvas_pointer_event(
    ShuiLiveCanvas *lc,
    int local_x,
    int local_y,
    int phase)
{
    int inside, nx, ny, dx, dy;
    if (!lc) return 0;

    inside = shui_live_canvas_map_point(lc, local_x, local_y, &nx, &ny, &dx, &dy);
    if (phase == SHUI_LC_PHASE_DOWN) {
        if (!inside) return 0;
        lc->dragging = 1;
    } else if (phase == SHUI_LC_PHASE_DRAG) {
        if (!lc->dragging) return 0;
    } else if (phase == SHUI_LC_PHASE_UP) {
        if (!lc->dragging) return 0;
        lc->dragging = 0;
    } else {
        return 0;
    }

    if (lc->on_pointer) {
        lc->on_pointer(lc->user, nx, ny, dx, dy, phase);
    }
    return 1;
}

/* ========================================================================= */
/* 5. Generic Fixed-Point JSON Parameter Serializer                          */
/* ========================================================================= */

typedef struct {
    char  *buf;
    size_t cap;
    size_t len;
    int    err;
} JsonWriter;

static void jw_ch(JsonWriter *w, char c)
{
    if (w->err) return;
    if (w->len + 1u >= w->cap) {
        w->err = 1;
        return;
    }
    w->buf[w->len++] = c;
    w->buf[w->len] = '\0';
}

static void jw_str(JsonWriter *w, const char *s)
{
    size_t n;
    if (w->err || !s) return;
    n = strlen(s);
    if (w->len >= w->cap || n >= w->cap - w->len) {
        w->err = 1;
        return;
    }
    memcpy(w->buf + w->len, s, n);
    w->len += n;
    w->buf[w->len] = '\0';
}

static void jw_quoted_escaped(JsonWriter *w, const char *s, int reject_ctrl)
{
    const unsigned char *p = (const unsigned char *)(s ? s : "");
    jw_ch(w, '"');
    while (*p && !w->err) {
        unsigned char c = *p++;
        if (c == '"') {
            jw_str(w, "\\\"");
        } else if (c == '\\') {
            jw_str(w, "\\\\");
        } else if (c < 0x20u) {
            if (reject_ctrl) {
                w->err = 1;
                return;
            }
            if (c == '\b') jw_str(w, "\\b");
            else if (c == '\f') jw_str(w, "\\f");
            else if (c == '\n') jw_str(w, "\\n");
            else if (c == '\r') jw_str(w, "\\r");
            else if (c == '\t') jw_str(w, "\\t");
            else {
                char esc[8];
                int n = snprintf(esc, sizeof(esc), "\\u%04X", (unsigned int)c);
                if (n < 0 || (size_t)n >= sizeof(esc)) {
                    w->err = 1;
                    return;
                }
                jw_str(w, esc);
            }
        } else {
            jw_ch(w, (char)c);
        }
    }
    jw_ch(w, '"');
}

static void jw_fixed(JsonWriter *w, int32_t val, uint8_t digits)
{
    char tmp[32];
    uint32_t scale, mag, whole, frac;
    const char *sign = "";
    int n = -1;

    switch (digits) {
    case 1: scale = 10u; break;
    case 2: scale = 100u; break;
    case 3: scale = 1000u; break;
    case 4: scale = 10000u; break;
    default:
        w->err = 1;
        return;
    }

    if (val < 0) {
        sign = "-";
        /* Avoid signed overflow on INT32_MIN. */
        mag = (uint32_t)(-(val + 1)) + 1u;
    } else {
        mag = (uint32_t)val;
    }
    whole = mag / scale;
    frac = mag % scale;

    switch (digits) {
    case 1:
        n = snprintf(tmp, sizeof(tmp), "%s%lu.%01lu",
                     sign, (unsigned long)whole, (unsigned long)frac);
        break;
    case 2:
        n = snprintf(tmp, sizeof(tmp), "%s%lu.%02lu",
                     sign, (unsigned long)whole, (unsigned long)frac);
        break;
    case 3:
        n = snprintf(tmp, sizeof(tmp), "%s%lu.%03lu",
                     sign, (unsigned long)whole, (unsigned long)frac);
        break;
    case 4:
        n = snprintf(tmp, sizeof(tmp), "%s%lu.%04lu",
                     sign, (unsigned long)whole, (unsigned long)frac);
        break;
    default:
        break;
    }
    if (n < 0 || (size_t)n >= sizeof(tmp)) {
        w->err = 1;
        return;
    }
    jw_str(w, tmp);
}

int shui_dialog_encode_params_json(
    const ShuiParamBinding *bindings,
    int count,
    char *out_buf,
    size_t out_cap)
{
    JsonWriter w;
    int i;

    if (!out_buf || out_cap < 3u) return -1;
    out_buf[0] = '\0';
    if (count < 0 || (count > 0 && !bindings)) return -1;

    w.buf = out_buf;
    w.cap = out_cap;
    w.len = 0u;
    w.err = 0;

    jw_ch(&w, '{');
    for (i = 0; i < count && !w.err; ++i) {
        const ShuiParamBinding *b = &bindings[i];
        if (!b->key || !b->key[0]) {
            w.err = 1;
            break;
        }
        if (i > 0) jw_ch(&w, ',');
        jw_quoted_escaped(&w, b->key, 1);
        jw_ch(&w, ':');

        switch (b->kind) {
        case SHUI_PARAM_BOOL:
            jw_str(&w, b->i_val ? "true" : "false");
            break;
        case SHUI_PARAM_INT: {
            char tmp[24];
            int n = snprintf(tmp, sizeof(tmp), "%ld", (long)b->i_val);
            if (n < 0 || (size_t)n >= sizeof(tmp)) {
                w.err = 1;
            } else {
                jw_str(&w, tmp);
            }
            break;
        }
        case SHUI_PARAM_FIXED:
            jw_fixed(&w, b->i_val, b->fx_digits);
            break;
        case SHUI_PARAM_COLOR_HEX: {
            char tmp[12];
            int n = snprintf(tmp, sizeof(tmp), "\"#%02X%02X%02X\"",
                             (unsigned int)b->rgb[0],
                             (unsigned int)b->rgb[1],
                             (unsigned int)b->rgb[2]);
            if (n < 0 || (size_t)n >= sizeof(tmp)) {
                w.err = 1;
            } else {
                jw_str(&w, tmp);
            }
            break;
        }
        case SHUI_PARAM_STRING:
            jw_quoted_escaped(&w, b->s_val ? b->s_val : "", 0);
            break;
        default:
            w.err = 1;
            break;
        }
    }
    jw_ch(&w, '}');

    if (w.err) {
        out_buf[0] = '\0';
        return -1;
    }
    return (int)w.len;
}

/* ========================================================================= */
/* 6. Classic Mac OS 9 Platinum Renderers & Modal Color Picker Runner        */
/* ========================================================================= */

#if !defined(SHUI_HOST_TEST)

/* Non-Carbon AppearanceLib / Window / Control exports for Classic OS 9. */
extern pascal LONGINT CreateNewWindow(
    UInt32 windowClass,
    UInt32 attributes,
    const Rect *contentBounds,
    WindowPtr *outWindow);
extern pascal LONGINT SetThemeWindowBackground(
    WindowPtr inWindow,
    short inBrush,
    Boolean inUpdate);
extern pascal LONGINT SetThemeBackground(
    short inBrush,
    short inDepth,
    Boolean inColorDev);
extern pascal LONGINT GetThemeBrushAsColor(
    short inBrush,
    short inDepth,
    Boolean inColorDev,
    RGBColor *outColor);

static void dlg_theme_bg_apply(void)
{
    RGBColor tc;
    ForeColor(blackColor);
    if (SetThemeBackground(1 /* ThemeBrush dialog active */, 32, true) != 0) {
        if (GetThemeBrushAsColor(1, 32, true, &tc) == noErr) {
            RGBBackColor(&tc);
        } else {
            tc.red = tc.green = tc.blue = 0xDDDDu;
            RGBBackColor(&tc);
        }
    }
}

static void dlg_theme_bg_push(RGBColor *saved_bg)
{
    GetBackColor(saved_bg);
    dlg_theme_bg_apply();
}

static void dlg_theme_bg_pop(RGBColor *saved_bg)
{
    RGBBackColor(saved_bg);
    ForeColor(blackColor);
}
extern pascal OSErr SetControlData(
    ControlHandle inControl,
    short inPart,
    ResType inTagName,
    LONGINT inSize,
    const void *inData);

#define SHUI_DLG_MODAL_CLASS   4u /* kMovableModalWindowClass */
#define SHUI_DLG_DEFAULT_TAG   'dflt'
#define SHUI_DLG_PUSH_BUTTON   368

#define SHUI_DCOL_INK          0x172139u
#define SHUI_DCOL_PLATINUM     0xDDDDDDu
#define SHUI_DCOL_ACTIVE       0xB8C7DCu
#define SHUI_DCOL_PAPER        0xFFFFFFu
#define SHUI_DCOL_SHADE        0x888888u
#define SHUI_DCOL_ACCENT       0x3066AAu
#define SHUI_DCOL_SHADOW_STOP  0x222222u
#define SHUI_DCOL_MID_STOP     0x777777u
#define SHUI_DCOL_HIGH_STOP    0xEEEEEEu

static void dlg_color(unsigned long rgb)
{
    RGBColor c;
    c.red   = (unsigned short)(((rgb >> 16) & 0xFFu) * 257u);
    c.green = (unsigned short)(((rgb >> 8) & 0xFFu) * 257u);
    c.blue  = (unsigned short)((rgb & 0xFFu) * 257u);
    RGBForeColor(&c);
}

static void dlg_rgb(const uint8_t rgb[3])
{
    RGBColor c;
    c.red   = (unsigned short)((unsigned int)rgb[0] * 257u);
    c.green = (unsigned short)((unsigned int)rgb[1] * 257u);
    c.blue  = (unsigned short)((unsigned int)rgb[2] * 257u);
    RGBForeColor(&c);
}

static void dlg_box_fill(short x, short y, short w, short h, unsigned long rgb)
{
    Rect r;
    if (w <= 0 || h <= 0) return;
    SetRect(&r, x, y, (short)(x + w), (short)(y + h));
    dlg_color(rgb);
    PaintRect(&r);
}

static void dlg_bevel(short x, short y, short w, short h, unsigned long body, int down)
{
    unsigned long hi = down ? SHUI_DCOL_SHADE : SHUI_DCOL_PAPER;
    unsigned long lo = down ? SHUI_DCOL_PAPER : SHUI_DCOL_SHADE;
    if (w <= 0 || h <= 0) return;
    dlg_box_fill(x, y, w, h, body);
    dlg_box_fill(x, y, w, 1, hi);
    dlg_box_fill(x, y, 1, h, hi);
    dlg_box_fill(x, (short)(y + h - 1), w, 1, lo);
    dlg_box_fill((short)(x + w - 1), y, 1, h, lo);
    /* Restore foreground after bevel(..., 1) because sunken borders leave paper. */
    dlg_color(SHUI_DCOL_INK);
}

static void dlg_pstr(const char *src, Str255 dst)
{
    size_t n = src ? strlen(src) : 0u;
    if (n > 255u) n = 255u;
    dst[0] = (unsigned char)n;
    if (n > 0u) memcpy(dst + 1, src, n);
}

static void dlg_draw_clipped(short x, short y, short max_w, const char *s)
{
    short len;
    if (!s || max_w <= 4) return;
    len = (short)strlen(s);
    while (len > 0 && TextWidth((Ptr)s, 0, len) > max_w) {
        len--;
    }
    MoveTo(x, y);
    if (len > 0) DrawText((Ptr)s, 0, len);
}

void shui_dialog_draw_sections_mac(const ShuiDialogState *st)
{
    int i;
    RGBColor tc;
    unsigned long base_rgb = SHUI_DCOL_PLATINUM;
    if (!st) return;

    if (GetThemeBrushAsColor(1, 32, true, &tc) == noErr) {
        base_rgb = ((unsigned long)(tc.red >> 8) << 16) |
                   ((unsigned long)(tc.green >> 8) << 8) |
                   (unsigned long)(tc.blue >> 8);
    }

    TextFont(3);
    TextSize(10);
    TextFace(normal);

    if (st->layout == SHUI_DLG_SIDEBAR && st->rects.sidebar.w > 0) {
        dlg_bevel(st->rects.sidebar.x, st->rects.sidebar.y,
                  st->rects.sidebar.w, st->rects.sidebar.h,
                  SHUI_DCOL_PAPER, 1);
        for (i = 0; i < st->section_count; ++i) {
            ShuiRect row = shui_dialog_sidebar_row_rect(st, i);
            int active = (i == st->active_section);
            short tx;
            if (row.w <= 0 || row.h <= 0) continue;
            if (active) {
                dlg_box_fill((short)(row.x + 1), (short)(row.y + 1),
                             (short)(row.w - 2), (short)(row.h - 2),
                             SHUI_DCOL_ACTIVE);
            }
            tx = (short)(row.x + 6);
            if (st->sections[i].has_checkbox) {
                ShuiRect cb = shui_dialog_sidebar_checkbox_rect(st, i);
                dlg_bevel(cb.x, cb.y, cb.w, cb.h, SHUI_DCOL_PAPER, 1);
                if (st->sections[i].enabled) {
                    dlg_color(SHUI_DCOL_INK);
                    MoveTo((short)(cb.x + 2), (short)(cb.y + cb.h / 2));
                    LineTo((short)(cb.x + cb.w / 2 - 1), (short)(cb.y + cb.h - 3));
                    LineTo((short)(cb.x + cb.w - 2), (short)(cb.y + 2));
                }
                tx = (short)(row.x + st->checkbox_col_w + 2);
            }
            dlg_color(SHUI_DCOL_INK);
            TextFace(active ? bold : normal);
            dlg_draw_clipped(tx, (short)(row.y + row.h - 6),
                             (short)((int)row.x + (int)row.w - (int)tx - 4),
                             st->sections[i].label);
        }
    } else if (st->layout == SHUI_DLG_TABS && st->rects.tabs.w > 0) {
        for (i = 0; i < st->section_count; ++i) {
            ShuiRect tr = shui_dialog_tab_rect(st, i);
            int active = (i == st->active_section);
            if (tr.w <= 0 || tr.h <= 0) continue;
            dlg_bevel(tr.x, tr.y, tr.w, tr.h,
                      active ? SHUI_DCOL_PAPER : base_rgb, active ? 1 : 0);
            dlg_color(SHUI_DCOL_INK);
            TextFace(active ? bold : normal);
            dlg_draw_clipped((short)(tr.x + 6), (short)(tr.y + tr.h - 6),
                             (short)(tr.w - 12), st->sections[i].label);
        }
    }

    TextFace(normal);
    dlg_color(SHUI_DCOL_INK);
}

static unsigned long dlg_theme_bg(void)
{
    RGBColor tc;
    if (GetThemeBrushAsColor(1, 32, true, &tc) == noErr) {
        return ((unsigned long)(tc.red >> 8) << 16) |
               ((unsigned long)(tc.green >> 8) << 8) |
               (unsigned long)(tc.blue >> 8);
    }
    return SHUI_DCOL_PLATINUM;
}

static int cp2d_sv_x_for_s(ShuiRect sv_rect, int s_pct)
{
    return (int)sv_rect.x + (i_clamp(s_pct, 0, 100) * ((int)sv_rect.w - 1)) / 100;
}

static int cp2d_sv_y_for_b(ShuiRect sv_rect, int b_pct)
{
    return (int)sv_rect.y + ((100 - i_clamp(b_pct, 0, 100)) * ((int)sv_rect.h - 1)) / 100;
}

static int cp2d_hue_y_for_h(ShuiRect hue_rect, int h_deg)
{
    int h = wrap_hue_360(h_deg);
    return (int)hue_rect.y + 1 + (h * ((int)hue_rect.h - 3)) / 359;
}

static void cp2d_draw_sv_patch(
    const ShuiColorPicker2D *cp,
    int rx0, int ry0, int rx1, int ry1)
{
    const int step = 4;
    int inner_w, inner_h, x, y, start_x, start_y;
    Rect r;
    uint8_t rgb[3];

    if (!cp || cp->sv_rect.w <= 2 || cp->sv_rect.h <= 2) return;
    inner_w = (int)cp->sv_rect.w - 1;
    inner_h = (int)cp->sv_rect.h - 1;

    rx0 = i_clamp(rx0, 1, inner_w);
    ry0 = i_clamp(ry0, 1, inner_h);
    rx1 = i_clamp(rx1, 1, inner_w);
    ry1 = i_clamp(ry1, 1, inner_h);
    if (rx0 >= rx1 || ry0 >= ry1) return;

    start_y = 1 + ((ry0 - 1) / step) * step;
    start_x = 1 + ((rx0 - 1) / step) * step;

    for (y = start_y; y < ry1; y += step) {
        int b = 100 - (y * 100) / inner_h;
        int bh = step;
        if (y + bh > inner_h) bh = inner_h - y;
        for (x = start_x; x < rx1; x += step) {
            int s = (x * 100) / inner_w;
            int bw = step;
            if (x + bw > inner_w) bw = inner_w - x;
            shui_hsb_to_rgb(cp->h_deg, s, b, rgb);
            dlg_rgb(rgb);
            SetRect(&r,
                    (short)(cp->sv_rect.x + x),
                    (short)(cp->sv_rect.y + y),
                    (short)(cp->sv_rect.x + x + bw),
                    (short)(cp->sv_rect.y + y + bh));
            PaintRect(&r);
        }
    }
}

static void cp2d_draw_sv_crosshair(const ShuiColorPicker2D *cp)
{
    int cx, cy;
    Rect inner_r, r;
    RgnHandle saved_clip;

    if (!cp || cp->sv_rect.w <= 2 || cp->sv_rect.h <= 2) return;
    SetRect(&inner_r,
            (short)(cp->sv_rect.x + 1),
            (short)(cp->sv_rect.y + 1),
            (short)(cp->sv_rect.x + cp->sv_rect.w - 1),
            (short)(cp->sv_rect.y + cp->sv_rect.h - 1));
    saved_clip = NewRgn();
    if (saved_clip) {
        GetClip(saved_clip);
        ClipRect(&inner_r);
    }
    cx = cp2d_sv_x_for_s(cp->sv_rect, cp->s_pct);
    cy = cp2d_sv_y_for_b(cp->sv_rect, cp->b_pct);
    dlg_color((cp->b_pct > 55 && cp->s_pct < 45) ? SHUI_DCOL_INK : SHUI_DCOL_PAPER);
    SetRect(&r, (short)(cx - 4), (short)(cy - 4), (short)(cx + 5), (short)(cy + 5));
    FrameOval(&r);
    if (saved_clip) {
        SetClip(saved_clip);
        DisposeRgn(saved_clip);
    }
    dlg_color(SHUI_DCOL_INK);
}

static void cp2d_draw_hue_tick_line(const ShuiColorPicker2D *cp, int h_deg, unsigned long col)
{
    int hy;
    if (!cp || cp->hue_rect.w <= 2 || cp->hue_rect.h <= 2) return;
    hy = cp2d_hue_y_for_h(cp->hue_rect, h_deg);
    dlg_color(col);
    MoveTo((short)(cp->hue_rect.x - 2), (short)hy);
    LineTo((short)(cp->hue_rect.x - 1), (short)hy);
    MoveTo((short)(cp->hue_rect.x + cp->hue_rect.w), (short)hy);
    LineTo((short)(cp->hue_rect.x + cp->hue_rect.w + 1), (short)hy);
    MoveTo((short)(cp->hue_rect.x + 1), (short)hy);
    LineTo((short)(cp->hue_rect.x + cp->hue_rect.w - 2), (short)hy);
    dlg_color(SHUI_DCOL_INK);
}

static void cp2d_erase_and_draw_hue_tick(
    const ShuiColorPicker2D *cp,
    int old_h,
    int new_h,
    unsigned long bg_rgb)
{
    int old_y, scan_h;
    uint8_t rgb[3];
    if (!cp || cp->hue_rect.w <= 2 || cp->hue_rect.h <= 2) return;

    old_y = cp2d_hue_y_for_h(cp->hue_rect, old_h);
    /* Erase old tick strictly in the 2px left/right indicator gutters. */
    dlg_box_fill((short)(cp->hue_rect.x - 2), (short)old_y, 2, 1, bg_rgb);
    dlg_box_fill((short)(cp->hue_rect.x + cp->hue_rect.w), (short)old_y, 2, 1, bg_rgb);

    /* Restore the single overwritten hue scanline inside the bar. */
    scan_h = ((old_y - (int)cp->hue_rect.y - 1) * 359) /
             (((int)cp->hue_rect.h - 3) > 0 ? ((int)cp->hue_rect.h - 3) : 1);
    shui_hsb_to_rgb(scan_h, 100, 100, rgb);
    dlg_rgb(rgb);
    MoveTo((short)(cp->hue_rect.x + 1), (short)old_y);
    LineTo((short)(cp->hue_rect.x + cp->hue_rect.w - 2), (short)old_y);

    cp2d_draw_hue_tick_line(cp, new_h, SHUI_DCOL_INK);
}

static void cp2d_fill_swatch_inner(ShuiRect sw, const uint8_t rgb[3])
{
    Rect r;
    if (sw.w <= 2 || sw.h <= 2) return;
    dlg_rgb(rgb);
    SetRect(&r,
            (short)(sw.x + 1),
            (short)(sw.y + 1),
            (short)(sw.x + sw.w - 1),
            (short)(sw.y + sw.h - 1));
    PaintRect(&r);
    dlg_color(SHUI_DCOL_INK);
}

static void cp2d_draw_full_with_bg(const ShuiColorPicker2D *cp, unsigned long bg_rgb)
{
    int y, span_h;
    uint8_t rgb[3];

    if (!cp) return;

    /* 2D S/B spectrum box (4px block steps keep Classic PPC redraws snappy). */
    if (cp->sv_rect.w > 2 && cp->sv_rect.h > 2) {
        dlg_bevel(cp->sv_rect.x, cp->sv_rect.y,
                  cp->sv_rect.w, cp->sv_rect.h,
                  SHUI_DCOL_PAPER, 1);
        cp2d_draw_sv_patch(cp, 1, 1, (int)cp->sv_rect.w - 1, (int)cp->sv_rect.h - 1);
        cp2d_draw_sv_crosshair(cp);
    }

    /* Vertical Hue bar with cleared 2px indicator gutters. */
    if (cp->hue_rect.w > 2 && cp->hue_rect.h > 2) {
        dlg_box_fill((short)(cp->hue_rect.x - 2), cp->hue_rect.y, 2, cp->hue_rect.h, bg_rgb);
        dlg_box_fill((short)(cp->hue_rect.x + cp->hue_rect.w), cp->hue_rect.y, 2, cp->hue_rect.h, bg_rgb);
        dlg_bevel(cp->hue_rect.x, cp->hue_rect.y,
                  cp->hue_rect.w, cp->hue_rect.h,
                  SHUI_DCOL_PAPER, 1);
        span_h = ((int)cp->hue_rect.h - 3) > 0 ? ((int)cp->hue_rect.h - 3) : 1;
        for (y = 1; y < (int)cp->hue_rect.h - 1; ++y) {
            int h = ((y - 1) * 359) / span_h;
            shui_hsb_to_rgb(h, 100, 100, rgb);
            dlg_rgb(rgb);
            MoveTo((short)(cp->hue_rect.x + 1), (short)(cp->hue_rect.y + y));
            LineTo((short)(cp->hue_rect.x + cp->hue_rect.w - 2), (short)(cp->hue_rect.y + y));
        }
        cp2d_draw_hue_tick_line(cp, cp->h_deg, SHUI_DCOL_INK);
    }

    /* Before/after swatches. */
    if (cp->old_swatch.w > 2 && cp->old_swatch.h > 2) {
        dlg_bevel(cp->old_swatch.x, cp->old_swatch.y,
                  cp->old_swatch.w, cp->old_swatch.h,
                  SHUI_DCOL_PAPER, 1);
        cp2d_fill_swatch_inner(cp->old_swatch, cp->orig_rgb);
    }
    if (cp->new_swatch.w > 2 && cp->new_swatch.h > 2) {
        dlg_bevel(cp->new_swatch.x, cp->new_swatch.y,
                  cp->new_swatch.w, cp->new_swatch.h,
                  SHUI_DCOL_PAPER, 1);
        cp2d_fill_swatch_inner(cp->new_swatch, cp->cur_rgb);
    }

    dlg_color(SHUI_DCOL_INK);
}

void shui_cp2d_draw_mac(const ShuiColorPicker2D *cp)
{
    if (!cp) return;
    cp2d_draw_full_with_bg(cp, dlg_theme_bg());
}

void shui_anchor_grid_draw_mac(ShuiRect grid_rect, int active_cell)
{
    int i;
    if (grid_rect.w <= 0 || grid_rect.h <= 0) return;

    dlg_bevel(grid_rect.x, grid_rect.y, grid_rect.w, grid_rect.h,
              SHUI_DCOL_PLATINUM, 1);
    for (i = 0; i < 9; ++i) {
        ShuiRect cr = shui_anchor_grid_cell_rect(grid_rect, i);
        int cx = (int)cr.x + (int)cr.w / 2;
        int cy = (int)cr.y + (int)cr.h / 2;
        int dx = 0, dy = 0;
        dlg_bevel((short)(cr.x + 1), (short)(cr.y + 1),
                  (short)(cr.w - 2), (short)(cr.h - 2),
                  (i == active_cell) ? SHUI_DCOL_ACTIVE : SHUI_DCOL_PAPER,
                  (i == active_cell) ? 1 : 0);
        if (i == active_cell) {
            dlg_box_fill((short)(cx - 3), (short)(cy - 3), 6, 6, SHUI_DCOL_INK);
        } else if (shui_anchor_grid_arrow_vec(active_cell, i, &dx, &dy)) {
            int x0 = cx - dx * 3;
            int y0 = cy - dy * 3;
            int x1 = cx + dx * 3;
            int y1 = cy + dy * 3;
            dlg_color(SHUI_DCOL_INK);
            MoveTo((short)x0, (short)y0);
            LineTo((short)x1, (short)y1);
            if (dx != 0) {
                MoveTo((short)(x1 - dx * 2), (short)(y1 - 2));
                LineTo((short)x1, (short)y1);
                LineTo((short)(x1 - dx * 2), (short)(y1 + 2));
            } else {
                MoveTo((short)(x1 - 2), (short)(y1 - dy * 2));
                LineTo((short)x1, (short)y1);
                LineTo((short)(x1 + 2), (short)(y1 - dy * 2));
            }
        }
    }
    dlg_color(SHUI_DCOL_INK);
}

void shui_histogram_draw_mac(
    ShuiRect box,
    const uint32_t *bins,
    int bin_count,
    const ShuiHistogramStops *stops)
{
    int heights[SHUI_HIST_BINS];
    int i, inner_w, inner_h, count;

    if (box.w <= 4 || box.h <= 4) return;
    dlg_bevel(box.x, box.y, box.w, box.h, SHUI_DCOL_PAPER, 1);

    if (!bins || bin_count <= 0) return;
    count = (bin_count > (int)SHUI_HIST_BINS) ? (int)SHUI_HIST_BINS : bin_count;
    inner_w = (int)box.w - 2;
    inner_h = (int)box.h - 2;

    if (shui_histogram_normalize(bins, count, inner_h, heights)) {
        dlg_color(SHUI_DCOL_INK);
        for (i = 0; i < inner_w; ++i) {
            int bi = (i * count) / inner_w;
            int bh = heights[bi];
            if (bh > 0) {
                short x = (short)(box.x + 1 + i);
                short y_bot = (short)(box.y + box.h - 2);
                MoveTo(x, y_bot);
                LineTo(x, (short)(y_bot - bh + 1));
            }
        }
    }

    if (stops && stops->has_stops) {
        short sx = (short)(box.x + 1 + ((int)stops->shadow_pt * (inner_w - 1)) / 255);
        short mx = (short)(box.x + 1 + ((int)stops->mid_pt * (inner_w - 1)) / 255);
        short hx = (short)(box.x + 1 + ((int)stops->highlight_pt * (inner_w - 1)) / 255);
        short yb = (short)(box.y + box.h - 1);
        dlg_box_fill((short)(sx - 2), yb, 5, 4, SHUI_DCOL_SHADOW_STOP);
        dlg_box_fill((short)(mx - 2), yb, 5, 4, SHUI_DCOL_MID_STOP);
        dlg_box_fill((short)(hx - 2), yb, 5, 4, SHUI_DCOL_HIGH_STOP);
        dlg_color(SHUI_DCOL_INK);
    }
}

void shui_curve_draw_mac(
    const ShuiCurveSpline *cs,
    ShuiRect box,
    const uint32_t *opt_hist256)
{
    int i, inner_w, inner_h;
    if (!cs || box.w <= 4 || box.h <= 4) return;

    if (opt_hist256) {
        shui_histogram_draw_mac(box, opt_hist256, (int)SHUI_HIST_BINS, NULL);
    } else {
        dlg_bevel(box.x, box.y, box.w, box.h, SHUI_DCOL_PAPER, 1);
    }

    inner_w = (int)box.w - 2;
    inner_h = (int)box.h - 2;

    /* 4x4 reference grid. */
    dlg_color(SHUI_DCOL_PLATINUM);
    for (i = 1; i < 4; ++i) {
        short gx = (short)(box.x + 1 + (inner_w * i) / 4);
        short gy = (short)(box.y + 1 + (inner_h * i) / 4);
        MoveTo(gx, (short)(box.y + 1));
        LineTo(gx, (short)(box.y + box.h - 2));
        MoveTo((short)(box.x + 1), gy);
        LineTo((short)(box.x + box.w - 2), gy);
    }

    /* Evaluated LUT curve. */
    dlg_color(SHUI_DCOL_INK);
    for (i = 0; i < 256; ++i) {
        short px = (short)(box.x + 1 + (i * (inner_w - 1) + 127) / 255);
        short py = (short)(box.y + 1 + ((255 - (int)cs->lut[i]) * (inner_h - 1) + 127) / 255);
        if (i == 0) MoveTo(px, py);
        else LineTo(px, py);
    }

    /* Control point handles. */
    for (i = 0; i < cs->count; ++i) {
        short px = (short)(box.x + 1 + ((int)cs->pts[i].x * (inner_w - 1) + 127) / 255);
        short py = (short)(box.y + 1 + ((255 - (int)cs->pts[i].y) * (inner_h - 1) + 127) / 255);
        dlg_box_fill((short)(px - 2), (short)(py - 2), 5, 5, SHUI_DCOL_ACCENT);
    }
    dlg_color(SHUI_DCOL_INK);
}

void shui_live_canvas_draw_mac(
    const ShuiLiveCanvas *lc,
    GWorldPtr src_gw,
    int src_w,
    int src_h)
{
    ShuiRect r;
    PixMapHandle pm;
    CGrafPtr saved;
    GDHandle dev;
    RGBColor fgc, bgc;
    Rect src_r, dst_r;

    if (!lc) return;
    r = shui_live_canvas_clamp_rect(lc->view_rect);
    if (r.w <= 2 || r.h <= 2) return;

    dlg_bevel(r.x, r.y, r.w, r.h, SHUI_DCOL_PAPER, 1);

    if (!src_gw || src_w <= 0 || src_h <= 0) return;
    pm = GetGWorldPixMap(src_gw);
    if (!pm || !LockPixels(pm)) return;

    SetRect(&src_r, 0, 0, (short)src_w, (short)src_h);
    SetRect(&dst_r,
            (short)(r.x + 1),
            (short)(r.y + 1),
            (short)(r.x + r.w - 1),
            (short)(r.y + r.h - 1));
    if (GetGWorld(&saved, &dev), saved) {
        GetForeColor(&fgc);
        GetBackColor(&bgc);
        /* Reset ForeColor/BackColor around CopyBits to avoid tinting. */
        ForeColor(blackColor);
        BackColor(whiteColor);
        CopyBits(&((GrafPtr)src_gw)->portBits,
                 &((GrafPtr)saved)->portBits,
                 &src_r, &dst_r, srcCopy, NULL);
        RGBForeColor(&fgc);
        RGBBackColor(&bgc);
    }
    UnlockPixels(pm);
    dlg_color(SHUI_DCOL_INK);
}

static void cp2d_draw_readouts(
    const ShuiColorPicker2D *cp,
    short x,
    short y,
    unsigned long bg_rgb)
{
    char line[48];
    dlg_box_fill(x, (short)(y - 12), 130, 62, bg_rgb);
    TextFont(3);
    TextSize(10);
    TextFace(normal);
    dlg_color(SHUI_DCOL_INK);

    snprintf(line, sizeof(line), "H: %3d  S: %3d%%  B: %3d%%",
             cp->h_deg, cp->s_pct, cp->b_pct);
    dlg_draw_clipped(x, y, 128, line);

    snprintf(line, sizeof(line), "R: %3d  G: %3d  B: %3d",
             (int)cp->cur_rgb[0], (int)cp->cur_rgb[1], (int)cp->cur_rgb[2]);
    dlg_draw_clipped(x, (short)(y + 18), 128, line);

    snprintf(line, sizeof(line), "Hex: #%02X%02X%02X",
             (unsigned int)cp->cur_rgb[0],
             (unsigned int)cp->cur_rgb[1],
             (unsigned int)cp->cur_rgb[2]);
    dlg_draw_clipped(x, (short)(y + 36), 128, line);
}

static void cp2d_update_sv_only(
    const ShuiColorPicker2D *cp,
    int old_s,
    int old_b,
    unsigned long bg_rgb)
{
    int ox = cp2d_sv_x_for_s(cp->sv_rect, old_s) - (int)cp->sv_rect.x;
    int oy = cp2d_sv_y_for_b(cp->sv_rect, old_b) - (int)cp->sv_rect.y;
    cp2d_draw_sv_patch(cp, ox - 6, oy - 6, ox + 7, oy + 7);
    cp2d_draw_sv_crosshair(cp);
    cp2d_fill_swatch_inner(cp->new_swatch, cp->cur_rgb);
    cp2d_draw_readouts(cp, 252, 82, bg_rgb);
}

static void cp2d_update_hue_only(
    const ShuiColorPicker2D *cp,
    int old_h,
    unsigned long bg_rgb)
{
    cp2d_draw_sv_patch(cp, 1, 1, (int)cp->sv_rect.w - 1, (int)cp->sv_rect.h - 1);
    cp2d_draw_sv_crosshair(cp);
    cp2d_erase_and_draw_hue_tick(cp, old_h, cp->h_deg, bg_rgb);
    cp2d_fill_swatch_inner(cp->new_swatch, cp->cur_rgb);
    cp2d_draw_readouts(cp, 252, 82, bg_rgb);
}

int shui_color_picker_run_mac(
    const char *title_utf8,
    const uint8_t initial_rgb[3],
    uint8_t out_rgb[3],
    const ShuiColorPickerCallbacks *cb)
{
    enum {
        kCpWinW = 392,
        kCpWinH = 276,
        kRefCancel = 1,
        kRefOk = 2
    };
    ShuiColorPicker2D cp;
    ShuiRect sv_r = make_rect(14, 16, 188, 188);
    ShuiRect hue_r = make_rect(214, 16, 22, 188);
    ShuiRect old_sw = make_rect(252, 16, 60, 40);
    ShuiRect new_sw = make_rect(318, 16, 60, 40);
    Rect screen, wr, cr;
    Str255 t;
    char title_mac[49];
    WindowPtr win = NULL;
    ControlHandle btn_cancel = NULL, btn_ok = NULL;
    GrafPtr saved_port;
    Boolean is_def = true;
    EventRecord ev;
    unsigned long bg_rgb;
    int done = 0, accepted = 0, preview_sent = 0;

    shui_cp2d_init(&cp, sv_r, hue_r, old_sw, new_sw, initial_rgb);
    screen = qd.screenBits.bounds;
    SetRect(&wr,
            (short)((screen.right - kCpWinW) / 2),
            (short)((screen.bottom - kCpWinH + 24) / 2),
            (short)((screen.right + kCpWinW) / 2),
            (short)((screen.bottom + kCpWinH + 24) / 2));
    if (wr.top < 42) OffsetRect(&wr, 0, (short)(42 - wr.top));

    GetPort(&saved_port);
    if (CreateNewWindow(SHUI_DLG_MODAL_CLASS, 0u, &wr, &win) != 0 || !win) {
        SetPort(saved_port);
        return 0;
    }

    shui_utf8_to_macroman(title_utf8 ? title_utf8 : "Color Picker",
                          title_mac, sizeof(title_mac));
    dlg_pstr(title_mac, t);
    SetWTitle(win, t);
    (void)SetThemeWindowBackground(win, 1, true);
    bg_rgb = dlg_theme_bg();
    SetPort(win);

    dlg_pstr("Cancel", t);
    SetRect(&cr, 240, 236, 304, 258);
    btn_cancel = NewControl(win, &cr, t, true, 0, 0, 1,
                            SHUI_DLG_PUSH_BUTTON, kRefCancel);
    dlg_pstr("OK", t);
    SetRect(&cr, 314, 236, 378, 258);
    btn_ok = NewControl(win, &cr, t, true, 0, 0, 1,
                        SHUI_DLG_PUSH_BUTTON, kRefOk);
    if (btn_ok) {
        (void)SetControlData(btn_ok, 0, SHUI_DLG_DEFAULT_TAG,
                             sizeof(Boolean), &is_def);
    }

    ShowWindow(win);
    SelectWindow(win);

    while (!done) {
        unsigned delay = 4u;
        if (cb && cb->on_cooperative_idle) {
            delay = cb->on_cooperative_idle(cb->user);
            if (delay == 0u || delay > 15u) delay = 2u;
        }
        if (!WaitNextEvent(everyEvent, &ev, delay, NULL)) continue;
        if (ev.what == updateEvt) {
            WindowPtr uw = (WindowPtr)ev.message;
            if (uw == win) {
                SetPort(win);
                BeginUpdate(win);
                EraseRect(&win->portRect);
                cp2d_draw_full_with_bg(&cp, bg_rgb);
                cp2d_draw_readouts(&cp, 252, 82, bg_rgb);
                {
                    RGBColor saved_bg;
                    dlg_theme_bg_push(&saved_bg);
                    DrawControls(win);
                    dlg_theme_bg_pop(&saved_bg);
                }
                EndUpdate(win);
            } else if (uw && cb && cb->on_update) {
                cb->on_update(cb->user, uw);
            }
        } else if (ev.what == keyDown || ev.what == autoKey) {
            int ch = ev.message & 0xFF;
            if (ch == 13 || ch == 3) { accepted = 1; done = 1; }
            else if (ch == 27 || ((ev.modifiers & cmdKey) && ch == '.')) {
                accepted = 0; done = 1;
            }
        } else if (ev.what == mouseDown) {
            WindowPtr hit = NULL;
            short part = FindWindow(ev.where, &hit);
            if (hit != win) continue;
            if (part == inDrag) {
                Rect dr = screen;
                dr.top += 20;
                DragWindow(win, ev.where, &dr);
            } else if (part == inGoAway) {
                if (TrackGoAway(win, ev.where)) { accepted = 0; done = 1; }
            } else if (part == inContent) {
                Point local = ev.where;
                ControlHandle ctrl = NULL;
                SetPort(win);
                GlobalToLocal(&local);
                if (FindControl(local, win, &ctrl) && ctrl) {
                    long ref = GetControlReference(ctrl);
                    RGBColor saved_bg;
                    short hit_part;
                    dlg_theme_bg_push(&saved_bg);
                    hit_part = TrackControl(ctrl, local, NULL);
                    dlg_theme_bg_pop(&saved_bg);
                    if (hit_part) {
                        if (ref == kRefCancel) { accepted = 0; done = 1; }
                        else if (ref == kRefOk) { accepted = 1; done = 1; }
                    }
                } else if (shui_rect_contains(cp.old_swatch, local.h, local.v)) {
                    int old_h = cp.h_deg;
                    shui_cp2d_revert(&cp);
                    cp2d_update_hue_only(&cp, old_h, bg_rgb);
                    if (cb && cb->on_preview) {
                        cb->on_preview(cb->user, cp.cur_rgb);
                        preview_sent = 1;
                    }
                } else if (shui_rect_contains(cp.sv_rect, local.h, local.v)) {
                    int changed = 0;
                    cp.dragging_part = SHUI_CP2D_PART_SV;
                    do {
                        Point mp;
                        int ns, nb;
                        GetMouse(&mp);
                        (void)shui_cp2d_hit_sv(cp.sv_rect, mp.h, mp.v, &ns, &nb);
                        if (ns != cp.s_pct || nb != cp.b_pct) {
                            int old_s = cp.s_pct;
                            int old_b = cp.b_pct;
                            shui_cp2d_set_sv(&cp, ns, nb);
                            cp2d_update_sv_only(&cp, old_s, old_b, bg_rgb);
                            changed = 1;
                        }
                    } while (StillDown());
                    cp.dragging_part = SHUI_CP2D_PART_NONE;
                    if (changed && cb && cb->on_preview) {
                        cb->on_preview(cb->user, cp.cur_rgb);
                        preview_sent = 1;
                    }
                } else if (shui_rect_contains(cp.hue_rect, local.h, local.v)) {
                    int changed = 0;
                    cp.dragging_part = SHUI_CP2D_PART_HUE;
                    do {
                        Point mp;
                        int nh;
                        GetMouse(&mp);
                        (void)shui_cp2d_hit_hue(cp.hue_rect, mp.h, mp.v, &nh);
                        if (nh != cp.h_deg) {
                            int old_h = cp.h_deg;
                            shui_cp2d_set_hue(&cp, nh);
                            cp2d_update_hue_only(&cp, old_h, bg_rgb);
                            changed = 1;
                        }
                    } while (StillDown());
                    cp.dragging_part = SHUI_CP2D_PART_NONE;
                    if (changed && cb && cb->on_preview) {
                        cb->on_preview(cb->user, cp.cur_rgb);
                        preview_sent = 1;
                    }
                }
            }
        }
    }

    if (!accepted && preview_sent && cb && cb->on_preview_clear) {
        cb->on_preview_clear(cb->user);
    }
    if (accepted && out_rgb) {
        out_rgb[0] = cp.cur_rgb[0];
        out_rgb[1] = cp.cur_rgb[1];
        out_rgb[2] = cp.cur_rgb[2];
    }

    (void)btn_cancel;
    KillControls(win);
    DisposeWindow(win);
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

#endif /* !SHUI_HOST_TEST */
