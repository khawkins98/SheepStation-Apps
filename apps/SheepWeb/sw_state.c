#include "sw_state.h"

#include <stdio.h>
#include <string.h>

static const SwBookmark kBookmarks[SW_BOOKMARK_COUNT] = {
    { "YouTube",                  "https://www.youtube.com/" },
    { "Big Buck Bunny (YouTube)", "https://www.youtube.com/watch?v=aqz-KE-bpKQ" },
    { "Wikipedia",                "https://en.wikipedia.org/wiki/Main_Page" },
    { "Hacker News",              "https://news.ycombinator.com/" },
    { "Example.com",              "https://example.com/" }
};

const SwBookmark *sw_bookmark(size_t idx)
{
    if (idx >= SW_BOOKMARK_COUNT) return NULL;
    return &kBookmarks[idx];
}

const char *sw_home_url(void)
{
    return kBookmarks[4].url;
}

static void copy_cstr(char *dst, size_t cap, const char *src)
{
    size_t n;
    if (!dst || cap == 0u) return;
    if (!src) {
        dst[0] = '\0';
        return;
    }
    n = strlen(src);
    if (n >= cap) n = cap - 1u;
    if (n > 0u) memcpy(dst, src, n);
    dst[n] = '\0';
}

static int clamp_int(int v, int lo, int hi)
{
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static uint32_t int_sqrt_floor(uint32_t n)
{
    uint32_t x = n;
    uint32_t y;
    if (n <= 1u) return n;
    y = (x >> 1) + (x & 1u);
    while (y < x) {
        x = y;
        y = (x + n / x) >> 1;
    }
    return x;
}

void sw_initial_window_rect(int screen_w, int screen_h,
                            int *out_x, int *out_y, int *out_w, int *out_h)
{
    int avail_w;
    int avail_h;
    int w;
    int h;
    int top = SW_MENUBAR_H + SW_TITLEBAR_H + 4;
    int side_pad = (screen_w <= 640) ? 4 : 16;
    int bot_pad = (screen_h <= 480) ? (SW_CONTROL_STRIP_H + 4) : (SW_CONTROL_STRIP_H + 16);

    avail_w = screen_w - side_pad * 2;
    avail_h = screen_h - top - bot_pad;
    if (avail_w < SW_MIN_WIN_W) avail_w = SW_MIN_WIN_W;
    if (avail_h < SW_MIN_WIN_H) avail_h = SW_MIN_WIN_H;

    if (screen_w <= 640) {
        w = avail_w;
        h = avail_h;
    } else if (screen_w <= 800) {
        w = avail_w;
        h = avail_h;
    } else {
        w = (avail_w > 1040) ? 1040 : avail_w;
        h = (avail_h > 720) ? 720 : avail_h;
    }

    if (out_w) *out_w = w;
    if (out_h) *out_h = h;
    if (out_x) *out_x = (screen_w - w) / 2;
    if (out_y) *out_y = top + (avail_h - h) / 2;
}

void sw_compute_layout(int win_w, int win_h, SwLayout *out)
{
    int content_h;
    if (!out) return;
    memset(out, 0, sizeof(*out));
    if (win_w < SW_MIN_WIN_W) win_w = SW_MIN_WIN_W;
    if (win_h < SW_MIN_WIN_H) win_h = SW_MIN_WIN_H;

    out->win_w = win_w;
    out->win_h = win_h;

    out->toolbar.x = 0;
    out->toolbar.y = 0;
    out->toolbar.w = win_w;
    out->toolbar.h = SW_TOOLBAR_H;

    out->tabstrip.x = 0;
    out->tabstrip.y = SW_TOOLBAR_H;
    out->tabstrip.w = win_w;
    out->tabstrip.h = SW_TABSTRIP_H;

    content_h = win_h - SW_TOOLBAR_H - SW_TABSTRIP_H - SW_STATUSBAR_H;
    if (content_h < 60) content_h = 60;

    out->viewport.x = 0;
    out->viewport.y = SW_TOOLBAR_H + SW_TABSTRIP_H;
    out->viewport.w = win_w - SW_SCROLLBAR_W;
    if (out->viewport.w < 120) out->viewport.w = 120;
    out->viewport.h = content_h;

    out->scrollbar.x = out->viewport.w;
    out->scrollbar.y = out->viewport.y;
    out->scrollbar.w = win_w - out->viewport.w;
    out->scrollbar.h = content_h;

    out->statusbar.x = 0;
    out->statusbar.y = out->viewport.y + out->viewport.h;
    out->statusbar.w = win_w - SW_SCROLLBAR_W;
    out->statusbar.h = win_h - out->statusbar.y;

    out->growbox.x = win_w - SW_SCROLLBAR_W;
    out->growbox.y = out->statusbar.y;
    out->growbox.w = SW_SCROLLBAR_W;
    out->growbox.h = out->statusbar.h;
}

void sw_clamp_viewport_dims(int req_w, int req_h, int *out_w, int *out_h)
{
    uint32_t w = (uint32_t)clamp_int(req_w, (int)WV_MIN_W, (int)WV_MAX_W);
    uint32_t h = (uint32_t)clamp_int(req_h, (int)WV_MIN_H, (int)WV_MAX_H);
    uint32_t max_pixels = SW_MAX_VIEWPORT_BYTES / 4u;

    if (w * h > max_pixels) {
        /* Scale down proportionally using pure integer arithmetic. */
        uint32_t scaled_w = int_sqrt_floor((max_pixels / h) * w);
        uint32_t scaled_h = (scaled_w > 0u) ? (scaled_w * h) / w : (uint32_t)WV_MIN_H;
        /* Tighten against rounding overshoot. */
        while (scaled_w > WV_MIN_W && scaled_w * scaled_h > max_pixels) {
            scaled_w--;
            scaled_h = (scaled_w * h) / w;
        }
        while (scaled_h > WV_MIN_H && scaled_w * scaled_h > max_pixels) {
            scaled_h--;
        }
        w = (scaled_w < WV_MIN_W) ? WV_MIN_W : scaled_w;
        h = (scaled_h < WV_MIN_H) ? WV_MIN_H : scaled_h;
    }

    if (out_w) *out_w = (int)w;
    if (out_h) *out_h = (int)h;
}

void sw_throbber_rect(const SwLayout *l, SwRect *out)
{
    if (!out) return;
    memset(out, 0, sizeof(*out));
    if (!l) return;
    out->x = l->win_w - 22;
    out->y = 10;
    out->w = 16;
    out->h = 16;
}

void sw_toolbar_button_rect(const SwLayout *l, int btn_idx, SwRect *out)
{
    enum { kBtnW = 26, kBtnH = 24, kBtnGap = 3 };
    if (!out) return;
    memset(out, 0, sizeof(*out));
    if (btn_idx < 0 || btn_idx >= SW_TBTN_COUNT) return;
    if (btn_idx == SW_TBTN_MUTE) {
        SwRect th;
        sw_throbber_rect(l, &th);
        out->x = l ? (th.x - 6 - kBtnW) : (6 + btn_idx * (kBtnW + kBtnGap));
    } else {
        out->x = 6 + btn_idx * (kBtnW + kBtnGap);
    }
    out->y = 6;
    out->w = kBtnW;
    out->h = kBtnH;
}

void sw_url_bar_rect(const SwLayout *l, SwRect *out)
{
    SwRect home_r;
    SwRect mute_r;
    if (!l || !out) return;
    sw_toolbar_button_rect(l, SW_TBTN_HOME, &home_r);
    sw_toolbar_button_rect(l, SW_TBTN_MUTE, &mute_r);
    out->x = home_r.x + home_r.w + 8;
    out->y = 7;
    out->w = mute_r.x - 8 - out->x;
    if (out->w < 80) out->w = 80;
    out->h = 22;
}

void sw_scroll_button_rect(const SwLayout *l, int btn_idx, SwRect *out)
{
    int x;
    int y;
    int h;
    int bh;
    if (!l || !out) return;
    memset(out, 0, sizeof(*out));
    if (btn_idx < 0 || btn_idx >= SW_SBTN_COUNT) return;

    x = l->scrollbar.x;
    y = l->scrollbar.y;
    h = l->scrollbar.h;
    bh = (h >= 88) ? 20 : (h / 4);
    if (bh < 12) bh = 12;

    out->x = x;
    out->w = l->scrollbar.w;
    out->h = bh;
    switch (btn_idx) {
    case SW_SBTN_UP:   out->y = y; break;
    case SW_SBTN_PGUP: out->y = y + bh; break;
    case SW_SBTN_PGDN: out->y = y + h - bh * 2; break;
    case SW_SBTN_DOWN: out->y = y + h - bh; break;
    default: break;
    }
}

void sw_tab_rect(const SwLayout *l, size_t count, size_t idx,
                 SwRect *out_tab, SwRect *out_close)
{
    int avail;
    int tw;
    int x;
    if (out_tab) memset(out_tab, 0, sizeof(*out_tab));
    if (out_close) memset(out_close, 0, sizeof(*out_close));
    if (!l || count == 0u || idx >= count) return;
    if (count > SW_UI_MAX_TABS) count = SW_UI_MAX_TABS;

    avail = l->tabstrip.w - 30; /* reserve room for '+' button */
    if (avail < 80) avail = 80;
    tw = avail / (int)count;
    if (tw > 180) tw = 180;
    if (tw < 60) tw = 60;
    x = 4 + (int)idx * (tw + 2);

    if (out_tab) {
        out_tab->x = x;
        out_tab->y = l->tabstrip.y + 2;
        out_tab->w = tw;
        out_tab->h = l->tabstrip.h - 2;
    }
    if (out_close) {
        out_close->x = x + tw - 15;
        out_close->y = l->tabstrip.y + 6;
        out_close->w = 11;
        out_close->h = 11;
    }
}

void sw_new_tab_rect(const SwLayout *l, size_t count, SwRect *out)
{
    SwRect last;
    if (!l || !out) return;
    memset(out, 0, sizeof(*out));
    if (count >= SW_UI_MAX_TABS) return;
    if (count == 0u) {
        out->x = 4;
    } else {
        sw_tab_rect(l, count, count - 1u, &last, NULL);
        out->x = last.x + last.w + 4;
    }
    out->y = l->tabstrip.y + 2;
    out->w = 20;
    out->h = 18;
}

static uint32_t sw_blend_rgb(uint32_t a, uint32_t b, int num, int den)
{
    int ar = (int)((a >> 16) & 0xFFu);
    int ag = (int)((a >> 8) & 0xFFu);
    int ab = (int)(a & 0xFFu);
    int br = (int)((b >> 16) & 0xFFu);
    int bg = (int)((b >> 8) & 0xFFu);
    int bb = (int)(b & 0xFFu);
    int r = ar + ((br - ar) * num) / den;
    int g = ag + ((bg - ag) * num) / den;
    int bl = ab + ((bb - ab) * num) / den;
    if (r < 0) r = 0;
    if (r > 255) r = 255;
    if (g < 0) g = 0;
    if (g > 255) g = 255;
    if (bl < 0) bl = 0;
    if (bl > 255) bl = 255;
    return ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)bl;
}

void sw_derive_theme_palette(uint32_t surface_rgb, uint32_t text_rgb,
                             int active, SwThemePalette *out)
{
    int sr = (int)((surface_rgb >> 16) & 0xFFu);
    int sg = (int)((surface_rgb >> 8) & 0xFFu);
    int sb = (int)(surface_rgb & 0xFFu);
    int lum = (sr * 299 + sg * 587 + sb * 114) / 1000;
    int is_light = (lum >= 128);
    if (!out) return;

    out->tab_active = surface_rgb & 0xFFFFFFu;
    if (is_light) {
        out->trough = sw_blend_rgb(surface_rgb, 0x000000u, 14, 100);
        out->tab_inactive = sw_blend_rgb(surface_rgb, 0x000000u, 7, 100);
        out->hi_edge = sw_blend_rgb(surface_rgb, 0xFFFFFFu, active ? 85 : 50, 100);
        out->lo_edge = sw_blend_rgb(surface_rgb, 0x000000u, active ? 35 : 22, 100);
        out->separator = sw_blend_rgb(surface_rgb, 0x000000u, active ? 46 : 28, 100);
    } else {
        out->trough = sw_blend_rgb(surface_rgb, 0x000000u, 36, 100);
        out->tab_inactive = sw_blend_rgb(surface_rgb, 0x000000u, 18, 100);
        out->hi_edge = sw_blend_rgb(surface_rgb, 0xFFFFFFu, active ? 24 : 14, 100);
        out->lo_edge = sw_blend_rgb(surface_rgb, 0x000000u, active ? 62 : 45, 100);
        out->separator = sw_blend_rgb(surface_rgb, 0x000000u, active ? 72 : 52, 100);
    }
    out->text_active = text_rgb & 0xFFFFFFu;
    out->text_inactive = sw_blend_rgb(text_rgb, surface_rgb, active ? 38 : 52, 100);
    out->close_glyph = active ? sw_blend_rgb(text_rgb, surface_rgb, 28, 100)
                              : out->text_inactive;
}

int sw_rect_contains(const SwRect *r, int x, int y)
{
    if (!r) return 0;
    return (x >= r->x && x < r->x + r->w && y >= r->y && y < r->y + r->h);
}

void sw_state_init(SwBrowserState *st)
{
    if (!st) return;
    memset(st, 0, sizeof(*st));
    st->active_idx = -1;
}

size_t sw_state_tab_count(const SwBrowserState *st)
{
    size_t i;
    size_t n = 0u;
    if (!st) return 0u;
    for (i = 0; i < SW_UI_MAX_TABS; ++i) {
        if (st->tabs[i].occupied) n++;
    }
    return n;
}

int sw_state_add_tab(SwBrowserState *st, uint16_t host_tab_id, const char *url)
{
    size_t i;
    if (!st) return -1;
    for (i = 0; i < SW_UI_MAX_TABS; ++i) {
        if (!st->tabs[i].occupied) {
            memset(&st->tabs[i], 0, sizeof(st->tabs[i]));
            st->tabs[i].occupied = 1u;
            st->tabs[i].host_tab_id = host_tab_id;
            copy_cstr(st->tabs[i].url, sizeof(st->tabs[i].url), url ? url : sw_home_url());
            st->active_idx = (int)i;
            return (int)i;
        }
    }
    return -1;
}

int sw_state_close_tab(SwBrowserState *st, int idx)
{
    size_t i;
    size_t count;
    int old_active;
    int next_active = -1;
    if (!st || idx < 0 || idx >= (int)SW_UI_MAX_TABS) return 0;
    if (!st->tabs[idx].occupied) return 0;

    old_active = st->active_idx;

    /* Compact slots left so tab strip order stays stable and predictable. */
    for (i = (size_t)idx; i + 1u < SW_UI_MAX_TABS; ++i) {
        st->tabs[i] = st->tabs[i + 1u];
    }
    memset(&st->tabs[SW_UI_MAX_TABS - 1u], 0, sizeof(st->tabs[0]));

    count = sw_state_tab_count(st);
    if (count == 0u) {
        next_active = -1;
    } else if (idx < old_active) {
        next_active = old_active - 1;
    } else if (idx == old_active) {
        next_active = (idx < (int)count) ? idx : ((int)count - 1);
    } else {
        next_active = (old_active < (int)count) ? old_active : ((int)count - 1);
    }
    st->active_idx = next_active;
    return 1;
}

int sw_state_select_tab(SwBrowserState *st, int idx)
{
    if (!st || idx < 0 || idx >= (int)SW_UI_MAX_TABS) return 0;
    if (!st->tabs[idx].occupied) return 0;
    st->active_idx = idx;
    return 1;
}

int sw_state_find_by_host_id(const SwBrowserState *st, uint16_t host_tab_id)
{
    size_t i;
    if (!st || host_tab_id == 0u) return -1;
    for (i = 0; i < SW_UI_MAX_TABS; ++i) {
        if (st->tabs[i].occupied && st->tabs[i].host_tab_id == host_tab_id) {
            return (int)i;
        }
    }
    return -1;
}

SwTab *sw_state_active(SwBrowserState *st)
{
    if (!st || st->active_idx < 0 || st->active_idx >= (int)SW_UI_MAX_TABS) return NULL;
    if (!st->tabs[st->active_idx].occupied) return NULL;
    return &st->tabs[st->active_idx];
}

const SwTab *sw_state_active_const(const SwBrowserState *st)
{
    if (!st || st->active_idx < 0 || st->active_idx >= (int)SW_UI_MAX_TABS) return NULL;
    if (!st->tabs[st->active_idx].occupied) return NULL;
    return &st->tabs[st->active_idx];
}

void sw_state_apply_json(SwTab *tab, const SwTabStateJson *js)
{
    if (!tab || !js) return;
    if (js->url[0]) copy_cstr(tab->url, sizeof(tab->url), js->url);
    copy_cstr(tab->title, sizeof(tab->title), js->title);
    copy_cstr(tab->hover, sizeof(tab->hover), js->hover);
    tab->loading = js->loading ? 1u : 0u;
    tab->progress = (js->progress > 100u) ? 100u : js->progress;
    tab->can_back = js->can_back ? 1u : 0u;
    tab->can_fwd = js->can_fwd ? 1u : 0u;
    tab->muted = js->muted ? 1u : 0u;
    tab->cursor = (js->cursor > WV_ST_CURSOR_MASK) ? WV_ST_CURSOR_MASK : js->cursor;
    if (js->frame_seq != 0u) tab->frame_seq = js->frame_seq;
    if (js->w != 0u) tab->src_w = js->w;
    if (js->h != 0u) tab->src_h = js->h;
}

void sw_state_apply_flags(SwTab *tab, uint32_t flags)
{
    if (!tab) return;
    tab->loading = (uint8_t)((flags & WV_ST_LOADING) ? 1u : 0u);
    tab->can_back = (uint8_t)((flags & WV_ST_CAN_BACK) ? 1u : 0u);
    tab->can_fwd = (uint8_t)((flags & WV_ST_CAN_FWD) ? 1u : 0u);
    tab->muted = (uint8_t)((flags & WV_ST_MUTED) ? 1u : 0u);
    tab->frame_ready = (uint8_t)((flags & WV_ST_FRAME_READY) ? 1u : 0u);
    tab->cursor = (uint8_t)sw_state_cursor(flags);
}

void sw_tab_label(const SwTab *tab, char *out, size_t out_cap)
{
    const char *src;
    if (!out || out_cap == 0u) return;
    if (!tab || !tab->occupied) {
        copy_cstr(out, out_cap, "New Tab");
        return;
    }
    if (tab->title[0]) {
        src = tab->title;
    } else if (tab->url[0]) {
        src = tab->url;
        if (strncmp(src, "https://", 8u) == 0) src += 8u;
        else if (strncmp(src, "http://", 7u) == 0) src += 7u;
    } else {
        src = "New Tab";
    }
    copy_cstr(out, out_cap, src);
}

void sw_window_title(const SwTab *tab, char *out, size_t out_cap)
{
    char lbl[96];
    if (!out || out_cap == 0u) return;
    if (!tab || !tab->occupied) {
        copy_cstr(out, out_cap, "SheepWeb");
        return;
    }
    sw_tab_label(tab, lbl, sizeof(lbl));
    snprintf(out, out_cap, "SheepWeb - %s", lbl);
}

void sw_format_status(const SwBrowserState *st, int host_enabled,
                      const char *override_msg, char *out, size_t out_cap)
{
    const SwTab *tab;
    if (!out || out_cap == 0u) return;
    out[0] = '\0';
    if (!host_enabled) {
        copy_cstr(out, out_cap,
                  "Host Web Service disabled. Enable WebView in SheepStation.");
        return;
    }
    if (override_msg && override_msg[0]) {
        copy_cstr(out, out_cap, override_msg);
        return;
    }
    tab = sw_state_active_const(st);
    if (!tab) {
        copy_cstr(out, out_cap, "Ready");
        return;
    }
    if (tab->hover[0]) {
        if (tab->muted) {
            snprintf(out, out_cap, "[Muted] %s", tab->hover);
        } else {
            copy_cstr(out, out_cap, tab->hover);
        }
        return;
    }
    if (tab->loading) {
        snprintf(out, out_cap, "Loading %u%% - %s%s",
                 (unsigned int)tab->progress,
                 tab->url[0] ? tab->url : "page",
                 tab->muted ? " [Muted]" : "");
        return;
    }
    if (tab->title[0]) {
        snprintf(out, out_cap, "%s%s",
                 tab->title, tab->muted ? " [Muted]" : "");
        return;
    }
    if (tab->url[0]) {
        snprintf(out, out_cap, "%s%s",
                 tab->url, tab->muted ? " [Muted]" : "");
        return;
    }
    copy_cstr(out, out_cap, tab->muted ? "Ready [Muted]" : "Ready");
}
