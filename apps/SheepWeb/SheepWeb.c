#include "sw_abi.h"
#include "sw_state.h"
#include "sw_wire.h"

#include "LabKit.h"
#include "Platinum.h"
#include "../../kit/GuestTools/gt_host_guard.h"

#include <stdio.h>
#include <string.h>

extern pascal Boolean IsWindowCollapsed(WindowPtr window);
/* Proportional scrollbar API omitted from Multiversal headers; exported by ControlsLib. */
extern pascal void SetControlViewSize(ControlHandle theControl, LONGINT viewSize);

/* Appearance Manager control procIDs / tags omitted from Multiverse.h. */
enum {
    kSwBevelSmallProc         = 32,  /* kControlBevelButtonSmallBevelProc */
    kSwBevelNormalProc        = 33,  /* kControlBevelButtonNormalBevelProc */
    kSwChasingArrowsProc      = 112, /* kControlChasingArrowsProc */
    kSwPlacardProc            = 224, /* kControlPlacardProc */
    kControlScrollBarLiveProc = 386, /* live proportional scrollbar CDEF 24 v2 */
    kSwBevelContentTag        = 0x636F6E74L, /* 'cont' */
    kCtrlRefToolbarBase       = 100,
    kCtrlRefVScroll           = 200,
    kCtrlRefPlacard           = 201,
    kCtrlRefNewTab            = 202,
    kCtrlRefThrobber          = 203
};

/* Menu IDs. */
enum {
    MENU_APPLE     = 128,
    MENU_FILE      = 129,
    MENU_EDIT      = 130,
    MENU_VIEW      = 131,
    MENU_HISTORY   = 132,
    MENU_BOOKMARKS = 133,
    MENU_WINDOW    = 134,
    MENU_HELP      = 135
};

/* Menu item indices. */
enum {
    APPLE_ABOUT = 1
};

enum {
    FILE_NEW_TAB = 1,
    FILE_OPEN_LOC,
    FILE_CLOSE_TAB,
    FILE_SEP1,
    FILE_QUIT
};

enum {
    EDIT_UNDO = 1,
    EDIT_SEP1,
    EDIT_CUT,
    EDIT_COPY,
    EDIT_PASTE,
    EDIT_CLEAR,
    EDIT_SEP2,
    EDIT_SELECT_ALL
};

enum {
    VIEW_RELOAD = 1,
    VIEW_STOP,
    VIEW_SEP1,
    VIEW_ZOOM_IN,
    VIEW_ZOOM_OUT,
    VIEW_ZOOM_RESET,
    VIEW_SEP2,
    VIEW_MUTE
};

enum {
    HIST_BACK = 1,
    HIST_FWD,
    HIST_SEP1,
    HIST_HOME
};

enum {
    HELP_ABOUT = 1
};

/* AppleEvent class/ID for external URL opens ('GURL'). */
enum {
    kAEClassGURL = 0x4755524Cu, /* 'GURL' */
    kAEEventGURL = 0x4755524Cu  /* 'GURL' */
};

/* Classic Mac scroll wheel/button deltas (logical pixels) and scrollbar range. */
enum {
    SW_SCROLL_LINE_PX         = 48,
    SW_SCROLL_PAGE_PX         = 160,
    SW_SCROLL_THUMB_STEP_PX   = 6,
    SW_SCROLL_WHEEL_MIN_TICKS = 2u,
    SW_SCROLL_BAR_MIN         = 0,
    SW_SCROLL_BAR_MAX         = 1000,
    SW_SCROLL_BAR_MID         = 500,
    SW_SCROLL_BAR_VIEW_SIZE   = 200
};

/* 68k MixedMode stub matching kit/SheepKit/StationNative.h (0xfe67).
 * Preserves d2/d3, zeros d0..d3 before trap, writes reply d0..d3 to out_regs. */
static uint16_t kWebViewTrapStub[] = {
    0x2f02,         /* move.l d2,-(sp) */
    0x2f03,         /* move.l d3,-(sp) */
    0x2f2f, 0x000c, /* move.l 12(sp),-(sp) -> pstr */
    0x42a7,         /* clr.l  -(sp)        -> dummy return slot */
    0x7000,         /* moveq  #0,d0 */
    0x7200,         /* moveq  #0,d1 */
    0x7400,         /* moveq  #0,d2 */
    0x7600,         /* moveq  #0,d3 */
    kGtHostCallOpcode, /* M68K_EMUL_OP_DEBUG_STR */
    0x508f,         /* addq.l #8,sp */
    0x226f, 0x0010, /* movea.l 16(sp),a1   -> out_regs */
    0x22c0,         /* move.l d0,(a1)+ */
    0x22c1,         /* move.l d1,(a1)+ */
    0x22c2,         /* move.l d2,(a1)+ */
    0x22c3,         /* move.l d3,(a1)+ */
    0x261f,         /* move.l (sp)+,d3 */
    0x241f,         /* move.l (sp)+,d2 */
    0x4e75          /* rts */
};
enum { kWebViewTrapProcInfo = 0x000003C1u };

/* Classic Mac OS Window Manager / OS event constants omitted from Multiversal. */
enum {
    kZoomDocProc      = 8,
    kSuspendResumeMsg = 1,
    kResumeFlag       = 1
};

/* Crisp 16x16 Classic Mac pointing-hand cursor for WV_CURSOR_HAND links. */
static Cursor kHandCursor = {
    {
        0x0C00, 0x1200, 0x1200, 0x1200,
        0x13C0, 0x12A0, 0x72A8, 0x92A4,
        0x8804, 0x4804, 0x2004, 0x2008,
        0x1010, 0x1010, 0x0FF0, 0x0000
    },
    {
        0x0C00, 0x1E00, 0x1E00, 0x1E00,
        0x1FC0, 0x1FE0, 0x7FF8, 0xFFFC,
        0xFFFC, 0x7FFC, 0x3FFC, 0x3FF8,
        0x1FF0, 0x1FF0, 0x0FF0, 0x0000
    },
    { 0, 6 }
};

/* Application globals. */
static WindowPtr         s_win = NULL;
static SwLayout          s_layout;
static SwBrowserState    s_state;
static TEHandle          s_url_te = NULL;
static Rect              s_url_view;
static int               s_url_focused = 0;
static int               s_win_active = 1;
static int               s_done = 0;
static int               s_registered = 0;
static int               s_zoomed = 0;
static Rect              s_saved_std_rect;
static int               s_has_saved_std = 0;

static MenuHandle        s_menu_apple = NULL;
static MenuHandle        s_menu_file = NULL;
static MenuHandle        s_menu_edit = NULL;
static MenuHandle        s_menu_view = NULL;
static MenuHandle        s_menu_hist = NULL;
static MenuHandle        s_menu_bmark = NULL;
static MenuHandle        s_menu_win = NULL;
static MenuHandle        s_menu_help = NULL;
static MenuHandle        s_os_help_menu = NULL;
static short             s_os_help_menu_id = 0;
static short             s_os_help_first_added = 0;
static short             s_os_help_about_item = 0;
static short             s_os_help_added_count = 0;

static UniversalProcPtr  s_trap_upp = NULL;
static AEEventHandlerUPP s_ae_core_upp = NULL;
static AEEventHandlerUPP s_ae_gurl_upp = NULL;

static int               s_host_enabled = 0;
static uint32_t          s_boot_epoch = 0u;
static uint32_t          s_host_caps = 0u;
static int               s_last_visible_sent = -1;
static int               s_cur_cursor = -1;

static GWorldPtr         s_gw = NULL;
static int               s_gw_w = 0;
static int               s_gw_h = 0;

static char              s_state_buf[WV_MAX_STATE_BYTES + 1u];
static char              s_status_override[192];
static unsigned long     s_status_override_until = 0u;
static unsigned long     s_last_state_tick = 0u;
static unsigned long     s_last_hover_tick = 0u;
static unsigned long     s_last_click_tick = 0u;
static Point             s_last_click_pt = { 0, 0 };
static unsigned long     s_last_frame_tick = 0u;
static unsigned long     s_last_wheel_tick = 0u;
static int               s_has_wheel_tick = 0;
static uint16_t          s_last_wheel_char = 0u;
static unsigned long     s_last_scroll_act_tick = 0u;
static int               s_has_scroll_act_tick = 0;
static int               s_scroll_prev_val = SW_SCROLL_BAR_MID;
static unsigned long     s_last_throb_tick = 0u;

static ControlHandle     s_tbtn[SW_TBTN_COUNT];
static int               s_tbtn_is_bevel[SW_TBTN_COUNT];
static int               s_tbtn_enabled[SW_TBTN_COUNT];
static int               s_tbtn_loading = -1;
static int               s_tbtn_muted = -1;
static ControlHandle     s_vscroll = NULL;
static int               s_vscroll_enabled = -1;
static ControlHandle     s_placard = NULL;
static int               s_placard_active = -1;
static ControlHandle     s_newtab_btn = NULL;
static int               s_newtab_is_bevel = 0;
static int               s_newtab_count = -1;
static int               s_newtab_enabled = -1;
static ControlHandle     s_throbber = NULL;
static int               s_throbber_vis = -1;
static ControlActionUPP  s_scroll_upp = NULL;

/* Forward declarations. */
static void inval_chrome(void);
static void inval_viewport(void);
static void draw_window(void);
static void sync_controls(void);
static void layout_controls(void);
static void sync_window_title(void);
static void sync_window_menu(void);
static void sync_url_bar_from_tab(void);
static void focus_url_bar(int select_all);
static void blur_url_bar(void);
static void open_new_tab_url_len(const char *url, size_t url_len);
static void open_new_tab_url(const char *url);
static void navigate_active_url(const char *raw_url, size_t raw_len);
static void close_tab_at(int idx);
static void select_tab_at(int idx);
static void show_about_dialog(void);
static void map_viewport_to_host(int vx, int vy, int *hx, int *hy);
static int  toolbar_button_enabled(int idx);

/* ---- Utilities ---- */

static void make_pstr(Str255 dst, const char *src)
{
    size_t n = src ? strlen(src) : 0u;
    if (n > 255u) n = 255u;
    dst[0] = (unsigned char)n;
    if (n > 0u) memcpy(dst + 1, src, n);
}

static void set_status_override(const char *msg, unsigned long ticks)
{
    if (!msg) {
        s_status_override[0] = '\0';
        s_status_override_until = 0u;
    } else {
        size_t n = strlen(msg);
        if (n >= sizeof(s_status_override)) n = sizeof(s_status_override) - 1u;
        memcpy(s_status_override, msg, n);
        s_status_override[n] = '\0';
        s_status_override_until = (unsigned long)TickCount() + ticks;
    }
    if (s_win) {
        Rect r;
        SetRect(&r, (short)s_layout.statusbar.x, (short)s_layout.statusbar.y,
                (short)(s_layout.statusbar.x + s_layout.statusbar.w),
                (short)(s_layout.statusbar.y + s_layout.statusbar.h));
        SetPort(s_win);
        InvalRect(&r);
    }
}

static const char *active_override(void)
{
    if (s_status_override[0] == '\0') return NULL;
    if ((long)((unsigned long)TickCount() - s_status_override_until) >= 0) {
        s_status_override[0] = '\0';
        return NULL;
    }
    return s_status_override;
}

static int window_is_collapsed(void)
{
    if (!s_win) return 1;
    return IsWindowCollapsed(s_win) ? 1 : 0;
}

static void map_viewport_to_host(int vx, int vy, int *hx, int *hy)
{
    int vw = s_layout.viewport.w;
    int vh = s_layout.viewport.h;
    int x = vx;
    int y = vy;
    if (vw > 0) {
        if (x < 0) x = 0;
        if (x >= vw) x = vw - 1;
    } else {
        x = 0;
    }
    if (vh > 0) {
        if (y < 0) y = 0;
        if (y >= vh) y = vh - 1;
    } else {
        y = 0;
    }
    if (s_gw_w > 0 && s_gw_h > 0 && vw > 0 && vh > 0) {
        if (s_gw_w != vw) {
            x = (int)(((uint32_t)x * (uint32_t)s_gw_w) / (uint32_t)vw);
        }
        if (s_gw_h != vh) {
            y = (int)(((uint32_t)y * (uint32_t)s_gw_h) / (uint32_t)vh);
        }
        if (x >= s_gw_w) x = s_gw_w - 1;
        if (y >= s_gw_h) y = s_gw_h - 1;
    }
    if (hx) *hx = x;
    if (hy) *hy = y;
}

static int toolbar_button_enabled(int idx)
{
    const SwTab *tab = sw_state_active_const(&s_state);
    if (!s_host_enabled || !tab) return 0;
    if (idx == SW_TBTN_BACK) return tab->can_back ? 1 : 0;
    if (idx == SW_TBTN_FWD)  return tab->can_fwd ? 1 : 0;
    return (idx >= 0 && idx < SW_TBTN_COUNT) ? 1 : 0;
}

/* ---- Host SHEEP-WEBVIEW v1.0 trap transport ---- */

static int wv_call(const uint8_t pstr[WV_ENVELOPE_PSTR_LEN], uint32_t out_regs[4])
{
    out_regs[0] = out_regs[1] = out_regs[2] = out_regs[3] = 0u;
    if (!s_trap_upp) return 0;
    CallUniversalProc(s_trap_upp, kWebViewTrapProcInfo, pstr, out_regs);
    return 1;
}

static int wv_hello(void)
{
    uint8_t env[WV_ENVELOPE_PSTR_LEN];
    uint32_t r[4];
    uint32_t expected_ver = sw_pack_proto_ver(WV_PROTO_MAJOR, WV_PROTO_MINOR);
    sw_encode_hello(env);
    if (!wv_call(env, r)) return 0;
    /* Without host interception, d0..d3 remain 0 and d1 != (1<<16)|0. */
    if (r[0] != WV_OK || r[1] != expected_ver || r[2] == 0u) {
        s_host_enabled = 0;
        s_boot_epoch = 0u;
        s_host_caps = 0u;
        return 0;
    }
    s_host_enabled = 1;
    s_boot_epoch = r[2];
    s_host_caps = r[3];
    return 1;
}

static void handle_bad_epoch(void)
{
    uint32_t old_epoch = s_boot_epoch;
    if (wv_hello() && s_boot_epoch != old_epoch) {
        size_t i;
        for (i = 0; i < SW_UI_MAX_TABS; ++i) {
            if (s_state.tabs[i].occupied) {
                s_state.tabs[i].host_tab_id = 0u;
                s_state.tabs[i].frame_seq = 0u;
                s_state.tabs[i].frame_ready = 0u;
            }
        }
        set_status_override("Host Web session restarted", 180u);
    }
}

static uint16_t wv_open_tab(int vw, int vh, const char *url)
{
    uint8_t env[WV_ENVELOPE_PSTR_LEN];
    uint32_t r[4];
    char url_buf[WV_MAX_URL_LEN + 1u];
    size_t ulen = 0u;
    int cw = vw, ch = vh;

    if (!s_host_enabled) return 0u;
    sw_clamp_viewport_dims(vw, vh, &cw, &ch);
    if (sw_normalize_url(url, url ? strlen(url) : 0u, url_buf, sizeof(url_buf), &ulen) != SW_URL_OK) {
        return 0u;
    }
    sw_encode_open_tab(env, s_boot_epoch, (uint16_t)cw, (uint16_t)ch,
                       (uint32_t)(uintptr_t)url_buf, (uint32_t)ulen);
    if (!wv_call(env, r)) return 0u;
    if (r[0] == WV_ERR_BAD_EPOCH) {
        handle_bad_epoch();
        return 0u;
    }
    if (r[0] != WV_OK) {
        set_status_override(sw_error_text(r[0]), 240u);
        return 0u;
    }
    if (r[1] == 0u || r[1] > WV_MAX_TABS) return 0u;
    return (uint16_t)r[1];
}

static void wv_close_tab(uint16_t host_tab_id)
{
    uint8_t env[WV_ENVELOPE_PSTR_LEN];
    uint32_t r[4];
    if (!s_host_enabled || host_tab_id == 0u) return;
    sw_encode_close_tab(env, s_boot_epoch, host_tab_id);
    (void)wv_call(env, r);
}

static int wv_navigate(uint16_t host_tab_id, const char *norm_url, size_t ulen)
{
    uint8_t env[WV_ENVELOPE_PSTR_LEN];
    uint32_t r[4];
    if (!s_host_enabled || host_tab_id == 0u) return 0;
    sw_encode_navigate(env, s_boot_epoch, host_tab_id,
                       (uint32_t)(uintptr_t)norm_url, (uint32_t)ulen);
    if (!wv_call(env, r)) return 0;
    if (r[0] == WV_ERR_BAD_EPOCH) {
        handle_bad_epoch();
        return 0;
    }
    if (r[0] != WV_OK) {
        set_status_override(sw_error_text(r[0]), 240u);
        return 0;
    }
    return 1;
}

static void wv_nav_action(uint16_t host_tab_id, uint32_t action)
{
    uint8_t env[WV_ENVELOPE_PSTR_LEN];
    uint32_t r[4];
    if (!s_host_enabled || host_tab_id == 0u) return;
    sw_encode_nav_action(env, s_boot_epoch, host_tab_id, action);
    if (wv_call(env, r) && r[0] == WV_ERR_BAD_EPOCH) {
        handle_bad_epoch();
    } else if (r[0] != WV_OK) {
        set_status_override(sw_error_text(r[0]), 180u);
    }
}

static void wv_resize(uint16_t host_tab_id, int vw, int vh)
{
    uint8_t env[WV_ENVELOPE_PSTR_LEN];
    uint32_t r[4];
    int cw = vw, ch = vh;
    if (!s_host_enabled || host_tab_id == 0u) return;
    sw_clamp_viewport_dims(vw, vh, &cw, &ch);
    sw_encode_resize(env, s_boot_epoch, host_tab_id, (uint16_t)cw, (uint16_t)ch);
    if (wv_call(env, r) && r[0] == WV_ERR_BAD_EPOCH) {
        handle_bad_epoch();
    }
}

static void wv_set_visible(uint16_t host_tab_id, int visible)
{
    uint8_t env[WV_ENVELOPE_PSTR_LEN];
    uint32_t r[4];
    if (!s_host_enabled || host_tab_id == 0u) return;
    sw_encode_set_visible(env, s_boot_epoch, host_tab_id, visible ? 1u : 0u);
    (void)wv_call(env, r);
}

static void wv_mouse(uint16_t host_tab_id, uint16_t kind, uint16_t mods, int x, int y)
{
    uint8_t env[WV_ENVELOPE_PSTR_LEN];
    uint32_t r[4];
    if (!s_host_enabled || host_tab_id == 0u) return;
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    if (x > 65535) x = 65535;
    if (y > 65535) y = 65535;
    sw_encode_mouse(env, s_boot_epoch, host_tab_id, kind, mods, (uint16_t)x, (uint16_t)y);
    (void)wv_call(env, r);
}

static void wv_scroll(uint16_t host_tab_id, int x, int y, int16_t dx, int16_t dy)
{
    uint8_t env[WV_ENVELOPE_PSTR_LEN];
    uint32_t r[4];
    if (!s_host_enabled || host_tab_id == 0u) return;
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    if (x > 65535) x = 65535;
    if (y > 65535) y = 65535;
    sw_encode_scroll(env, s_boot_epoch, host_tab_id, (uint16_t)x, (uint16_t)y, dx, dy);
    (void)wv_call(env, r);
}

static void wv_key(uint16_t host_tab_id, uint16_t kind, uint16_t mods,
                   uint16_t mac_vkey, uint16_t char_code)
{
    uint8_t env[WV_ENVELOPE_PSTR_LEN];
    uint32_t r[4];
    if (!s_host_enabled || host_tab_id == 0u) return;
    sw_encode_key(env, s_boot_epoch, host_tab_id, kind, mods, mac_vkey, char_code);
    (void)wv_call(env, r);
}

static void poll_active_state(void)
{
    SwTab *tab = sw_state_active(&s_state);
    uint8_t env[WV_ENVELOPE_PSTR_LEN];
    uint32_t r[4];
    char prev_url[WV_MAX_URL_LEN + 1u];
    char prev_title[256];
    char prev_hover[512];
    uint8_t prev_loading, prev_back, prev_fwd, prev_muted, prev_prog;
    SwTabStateJson js;

    if (!s_host_enabled || !tab || tab->host_tab_id == 0u) return;

    strncpy(prev_url, tab->url, sizeof(prev_url) - 1u);
    prev_url[sizeof(prev_url) - 1u] = '\0';
    strncpy(prev_title, tab->title, sizeof(prev_title) - 1u);
    prev_title[sizeof(prev_title) - 1u] = '\0';
    strncpy(prev_hover, tab->hover, sizeof(prev_hover) - 1u);
    prev_hover[sizeof(prev_hover) - 1u] = '\0';
    prev_loading = tab->loading;
    prev_back = tab->can_back;
    prev_fwd = tab->can_fwd;
    prev_muted = tab->muted;
    prev_prog = tab->progress;

    s_state_buf[0] = '\0';
    sw_encode_get_state(env, s_boot_epoch, tab->host_tab_id,
                        (uint32_t)(uintptr_t)s_state_buf, WV_MAX_STATE_BYTES);
    if (!wv_call(env, r)) return;
    if (r[0] == WV_ERR_BAD_EPOCH) {
        handle_bad_epoch();
        return;
    }
    if (r[0] != WV_OK) return;

    sw_state_apply_flags(tab, r[3]);
    if (r[1] > 0u && r[1] <= WV_MAX_STATE_BYTES) {
        s_state_buf[r[1]] = '\0';
        if (sw_parse_state_json(s_state_buf, (size_t)r[1], &js)) {
            sw_state_apply_json(tab, &js);
        }
    }

    if (strcmp(prev_url, tab->url) != 0 && !s_url_focused) {
        sync_url_bar_from_tab();
    }
    if (strcmp(prev_title, tab->title) != 0) {
        sync_window_title();
        sync_window_menu();
        sync_controls();
        inval_chrome();
    } else if (prev_loading != tab->loading || prev_back != tab->can_back ||
               prev_fwd != tab->can_fwd || prev_muted != tab->muted ||
               prev_prog != tab->progress || strcmp(prev_hover, tab->hover) != 0) {
        sync_controls();
        inval_chrome();
    }
}

/* ---- Offscreen 32-bit GWorld management (<= 6 MiB) ---- */

static void dispose_viewport_gworld(void)
{
    if (s_gw) {
        DisposeGWorld(s_gw);
        s_gw = NULL;
    }
    s_gw_w = 0;
    s_gw_h = 0;
}

static void ensure_viewport_gworld(int req_w, int req_h)
{
    int cw = req_w;
    int ch = req_h;
    Rect r;
    sw_clamp_viewport_dims(req_w, req_h, &cw, &ch);
    if (s_gw && s_gw_w == cw && s_gw_h == ch) return;
    dispose_viewport_gworld();
    SetRect(&r, 0, 0, (short)cw, (short)ch);
    if (NewGWorld(&s_gw, 32, &r, NULL, NULL, 0) == noErr && s_gw) {
        PixMapHandle pm = GetGWorldPixMap(s_gw);
        s_gw_w = cw;
        s_gw_h = ch;
        if (pm && LockPixels(pm)) {
            uint8_t *base = (uint8_t *)GetPixBaseAddr(pm);
            size_t rowbytes = (size_t)((*pm)->rowBytes & 0x3FFFu);
            if (base && rowbytes >= (size_t)cw * 4u) {
                memset(base, 0xFF, rowbytes * (size_t)ch);
            }
            UnlockPixels(pm);
        }
    } else {
        s_gw = NULL;
        s_gw_w = 0;
        s_gw_h = 0;
        set_status_override("Insufficient memory for browser viewport", 300u);
    }
}

static void blit_viewport_locked(PixMapHandle pm, const SwTab *tab)
{
    Rect src;
    Rect dst;
    RGBColor saved_fg, saved_bg;
    int sw = (tab && tab->src_w > 0u) ? (int)tab->src_w : s_gw_w;
    int sh = (tab && tab->src_h > 0u) ? (int)tab->src_h : s_gw_h;
    if (!s_win || !s_gw || !pm) return;
    if (sw > s_gw_w) sw = s_gw_w;
    if (sh > s_gw_h) sh = s_gw_h;
    if (sw <= 0 || sh <= 0) return;

    SetPort(s_win);
    SetRect(&src, 0, 0, (short)sw, (short)sh);
    SetRect(&dst,
            (short)s_layout.viewport.x,
            (short)s_layout.viewport.y,
            (short)(s_layout.viewport.x + s_layout.viewport.w),
            (short)(s_layout.viewport.y + s_layout.viewport.h));

    GetForeColor(&saved_fg);
    GetBackColor(&saved_bg);
    /* Reset ForeColor/BackColor around CopyBits to prevent Kaleidoscope tinting. */
    ForeColor(blackColor);
    BackColor(whiteColor);
    CopyBits(&((GrafPtr)s_gw)->portBits, &s_win->portBits, &src, &dst, srcCopy, NULL);
    RGBForeColor(&saved_fg);
    RGBBackColor(&saved_bg);
}

static void pump_active_frame(void)
{
    SwTab *tab = sw_state_active(&s_state);
    PixMapHandle pm;
    uint8_t env[WV_ENVELOPE_PSTR_LEN];
    uint32_t r[4];
    uint8_t *base;
    uint32_t rowbytes;

    if (!s_host_enabled || !tab || tab->host_tab_id == 0u) return;
    if (!s_gw || s_gw_w <= 0 || s_gw_h <= 0) return;
    if (window_is_collapsed()) return;

    pm = GetGWorldPixMap(s_gw);
    if (!pm || !LockPixels(pm)) return;

    base = (uint8_t *)GetPixBaseAddr(pm);
    rowbytes = (uint32_t)((*pm)->rowBytes & 0x3FFFu);
    if (base && rowbytes >= (uint32_t)s_gw_w * 4u) {
        sw_encode_acquire_frame(env, s_boot_epoch, tab->host_tab_id,
                                (uint32_t)(uintptr_t)base, rowbytes,
                                (uint16_t)s_gw_w, (uint16_t)s_gw_h,
                                tab->frame_seq);
        if (wv_call(env, r)) {
            if (r[0] == WV_ERR_BAD_EPOCH) {
                UnlockPixels(pm);
                handle_bad_epoch();
                return;
            }
            if (r[0] == WV_OK && r[1] != 0u) {
                RgnHandle saved_clip;
                Rect clip_r;
                tab->frame_seq = r[2];
                tab->src_w = (uint16_t)s_gw_w;
                tab->src_h = (uint16_t)s_gw_h;
                tab->frame_ready = 1u;
                SetPort(s_win);
                saved_clip = NewRgn();
                if (saved_clip) {
                    GetClip(saved_clip);
                    SetRect(&clip_r,
                            (short)s_layout.viewport.x,
                            (short)s_layout.viewport.y,
                            (short)(s_layout.viewport.x + s_layout.viewport.w),
                            (short)(s_layout.viewport.y + s_layout.viewport.h));
                    ClipRect(&clip_r);
                    blit_viewport_locked(pm, tab);
                    SetClip(saved_clip);
                    DisposeRgn(saved_clip);
                }
            }
        }
    }
    UnlockPixels(pm);
}

/* ---- URL bar (TextEdit supporting up to 2048 bytes) ---- */

static void url_setup_font(void)
{
    TextFont(3); /* Geneva */
    TextSize(10);
    TextFace(normal);
    ForeColor(blackColor);
    BackColor(whiteColor);
}

static void layout_url_te(void)
{
    SwRect ur;
    Rect dest;
    sw_url_bar_rect(&s_layout, &ur);
    SetRect(&s_url_view, (short)(ur.x + 3), (short)(ur.y + 3),
            (short)(ur.x + ur.w - 3), (short)(ur.y + ur.h - 2));
    if (!s_url_te) return;
    dest = s_url_view;
    /* Wide single-line destination rect so long URLs scroll smoothly with TEAutoView. */
    dest.right = (short)(dest.left + 8192);
    (**s_url_te).viewRect = s_url_view;
    (**s_url_te).destRect = dest;
    TECalText(s_url_te);
}

static void create_url_te(void)
{
    Rect dest;
    SetPort(s_win);
    url_setup_font();
    layout_url_te();
    dest = s_url_view;
    dest.right = (short)(dest.left + 8192);
    s_url_te = TENew(&dest, &s_url_view);
    if (s_url_te) {
        TEAutoView(true, s_url_te);
    }
}

static void dispose_url_te(void)
{
    if (s_url_te) {
        TEDeactivate(s_url_te);
        TEDispose(s_url_te);
        s_url_te = NULL;
    }
}

static void sync_url_bar_from_tab(void)
{
    const SwTab *tab = sw_state_active_const(&s_state);
    const char *url = (tab && tab->url[0]) ? tab->url : "";
    size_t len = strlen(url);
    if (!s_url_te || !s_win) return;
    if (len > WV_MAX_URL_LEN) len = WV_MAX_URL_LEN;
    SetPort(s_win);
    url_setup_font();
    TESetText((Ptr)url, (LONGINT)len, s_url_te);
    TESetSelect(0, 0, s_url_te);
    inval_chrome();
}

static size_t read_url_te(char *out, size_t cap)
{
    LONGINT n;
    if (!out || cap == 0u) return 0u;
    out[0] = '\0';
    if (!s_url_te) return 0u;
    n = (**s_url_te).teLength;
    if (n <= 0) return 0u;
    if ((size_t)n >= cap) n = (LONGINT)(cap - 1u);
    memcpy(out, *(**s_url_te).hText, (size_t)n);
    out[n] = '\0';
    return (size_t)n;
}

static int url_te_room(void)
{
    if (!s_url_te) return 0;
    return (int)WV_MAX_URL_LEN - (**s_url_te).teLength +
           ((**s_url_te).selEnd - (**s_url_te).selStart);
}

static void focus_url_bar(int select_all)
{
    if (!s_url_te || !s_win) return;
    s_url_focused = 1;
    SetPort(s_win);
    url_setup_font();
    if (s_win_active) TEActivate(s_url_te);
    if (select_all) {
        TESetSelect(0, (**s_url_te).teLength, s_url_te);
    }
    inval_chrome();
}

static void blur_url_bar(void)
{
    if (!s_url_focused) return;
    s_url_focused = 0;
    if (s_url_te && s_win) {
        SetPort(s_win);
        TEDeactivate(s_url_te);
    }
    inval_chrome();
}

static void url_edit_command(int item)
{
    if (!s_url_te || !s_win) return;
    SetPort(s_win);
    url_setup_font();
    if (item == EDIT_CUT || item == EDIT_COPY) {
        LONGINT a = (**s_url_te).selStart;
        LONGINT b = (**s_url_te).selEnd;
        char tmp[WV_MAX_URL_LEN + 1u];
        size_t len = read_url_te(tmp, sizeof(tmp));
        if (a < 0) a = 0;
        if (b < 0) b = 0;
        if (a > (LONGINT)len) a = (LONGINT)len;
        if (b > (LONGINT)len) b = (LONGINT)len;
        if (a >= b) return;
        if (ZeroScrap() != noErr || PutScrap(b - a, 'TEXT', (Ptr)(tmp + a)) != noErr) {
            set_status_override("Clipboard copy failed", 180u);
            return;
        }
        if (item == EDIT_CUT) {
            TEDelete(s_url_te);
            inval_chrome();
        }
    } else if (item == EDIT_PASTE) {
        LONGINT off = 0;
        LONGINT n = GetScrap(NULL, 'TEXT', &off);
        Handle h;
        if (n <= 0) return;
        if (n > (LONGINT)WV_MAX_URL_LEN || n > url_te_room()) {
            set_status_override("Clipboard text exceeds URL limit", 180u);
            return;
        }
        h = NewHandle(0);
        if (!h) return;
        n = GetScrap(h, 'TEXT', &off);
        if (n > 0 && n <= (LONGINT)WV_MAX_URL_LEN && n <= url_te_room()) {
            char paste[WV_MAX_URL_LEN + 1u];
            LONGINT i;
            memcpy(paste, *h, (size_t)n);
            for (i = 0; i < n; ++i) {
                unsigned char ch = (unsigned char)paste[i];
                if (ch < 32u || ch == 127u) paste[i] = ' ';
            }
            if ((**s_url_te).selStart != (**s_url_te).selEnd) {
                TEDelete(s_url_te);
            }
            TEInsert(paste, n, s_url_te);
            inval_chrome();
        } else if (n > (LONGINT)WV_MAX_URL_LEN || n > url_te_room()) {
            set_status_override("Clipboard text exceeds URL limit", 180u);
        }
        DisposeHandle(h);
    } else if (item == EDIT_CLEAR) {
        if ((**s_url_te).selStart < (**s_url_te).selEnd) {
            TEDelete(s_url_te);
            inval_chrome();
        }
    } else if (item == EDIT_SELECT_ALL) {
        TESetSelect(0, (**s_url_te).teLength, s_url_te);
        inval_chrome();
    }
}

/* ---- Cursor sync ---- */

static void apply_cursor_for_point(Point local)
{
    int want = WV_CURSOR_ARROW;
    if (!s_win_active || window_is_collapsed()) {
        want = WV_CURSOR_ARROW;
    } else {
        SwRect ur;
        sw_url_bar_rect(&s_layout, &ur);
        if (sw_rect_contains(&ur, local.h, local.v)) {
            want = WV_CURSOR_IBEAM;
        } else if (sw_rect_contains(&s_layout.viewport, local.h, local.v)) {
            const SwTab *tab = sw_state_active_const(&s_state);
            if (s_host_enabled && tab) {
                want = (int)tab->cursor;
            }
        }
    }

    if (want == s_cur_cursor) return;
    s_cur_cursor = want;
    if (want == WV_CURSOR_HAND) {
        SetCursor(&kHandCursor);
    } else if (want == WV_CURSOR_IBEAM) {
        CursHandle h = GetCursor(iBeamCursor);
        if (h) SetCursor(*h);
        else SetCursor(&qd.arrow);
    } else {
        SetCursor(&qd.arrow);
    }
}

/* ---- Invalidation & Platinum drawing ---- */

static void inval_chrome(void)
{
    Rect r;
    if (!s_win) return;
    SetPort(s_win);
    SetRect(&r, 0, 0, (short)s_layout.win_w, (short)(SW_TOOLBAR_H + SW_TABSTRIP_H));
    InvalRect(&r);
    SetRect(&r, (short)s_layout.scrollbar.x, (short)s_layout.scrollbar.y,
            (short)s_layout.win_w, (short)s_layout.win_h);
    InvalRect(&r);
    SetRect(&r, 0, (short)s_layout.statusbar.y, (short)s_layout.win_w, (short)s_layout.win_h);
    InvalRect(&r);
}

static void inval_viewport(void)
{
    Rect r;
    if (!s_win) return;
    SetPort(s_win);
    SetRect(&r, (short)s_layout.viewport.x, (short)s_layout.viewport.y,
            (short)(s_layout.viewport.x + s_layout.viewport.w),
            (short)(s_layout.viewport.y + s_layout.viewport.h));
    InvalRect(&r);
}

/* ---- Native Platinum controls ---- */

static void sw_apply_theme_bg(int active, RGBColor *saved)
{
    ThemeBrush brush = active ? kThemeBrushDialogBackgroundActive
                              : kThemeBrushDialogBackgroundInactive;
    if (saved) GetBackColor(saved);
    if (SetThemeBackground(brush, 32, true) != 0) {
        RGBColor c;
        if (GetThemeBrushAsColor(brush, 32, true, &c) != 0) {
            c.red = c.green = c.blue = 0xDDDD;
        }
        RGBBackColor(&c);
    }
    ForeColor(blackColor);
}

static OSErr sw_set_bevel_icon(ControlHandle ctrl, short icon_id)
{
    ControlButtonContentInfo info;
    if (!ctrl) return paramErr;
    memset(&info, 0, sizeof(info));
    info.contentType = kControlContentIconSuiteRes;
    info.u.resID = icon_id;
    return SetControlData(ctrl, 0, kSwBevelContentTag,
                          (Size)sizeof(info), (Ptr)&info);
}

static void sw_sync_window_theme_bg(void)
{
    ThemeBrush brush;
    if (!s_win) return;
    brush = s_win_active ? kThemeBrushDialogBackgroundActive
                         : kThemeBrushDialogBackgroundInactive;
    (void)SetThemeWindowBackground(s_win, brush, false);
}

static void scrollbar_ctrl_rect(Rect *out)
{
    SetRect(out,
            (short)s_layout.scrollbar.x,
            (short)(s_layout.viewport.y - 1),
            (short)(s_layout.win_w + 1),
            (short)(s_layout.growbox.y + 1));
}

static void placard_ctrl_rect(Rect *out)
{
    SetRect(out,
            -1,
            (short)s_layout.statusbar.y,
            (short)(s_layout.growbox.x + 1),
            (short)(s_layout.win_h + 1));
}

static void throbber_ctrl_rect(Rect *out)
{
    SwRect tr;
    sw_throbber_rect(&s_layout, &tr);
    SetRect(out, (short)tr.x, (short)tr.y,
            (short)(tr.x + tr.w), (short)(tr.y + tr.h));
}

static pascal void scroll_action_proc(ControlHandle ctrl, short part)
{
    SwTab *tab = sw_state_active(&s_state);
    int cx = s_layout.viewport.w / 2;
    int cy = s_layout.viewport.h / 2;
    if (!ctrl || ctrl != s_vscroll) return;
    if (!s_host_enabled || !tab || tab->host_tab_id == 0u) return;

    /* Host passes dy to CGEventCreateScrollWheelEvent: dy < 0 scrolls DOWN, dy > 0 scrolls UP. */
    if (part == inThumb) {
        int cur = (int)GetControlValue(ctrl);
        int delta = cur - s_scroll_prev_val;
        if (delta != 0) {
            int32_t dy = -(int32_t)delta * SW_SCROLL_THUMB_STEP_PX;
            if (dy > 1600) dy = 1600;
            if (dy < -1600) dy = -1600;
            wv_scroll(tab->host_tab_id, cx, cy, 0, (int16_t)dy);
            s_scroll_prev_val = cur;
            pump_active_frame();
        }
        return;
    }

    {
        unsigned long now = (unsigned long)TickCount();
        if (s_has_scroll_act_tick && (now - s_last_scroll_act_tick) < 2u) return;
        s_has_scroll_act_tick = 1;
        s_last_scroll_act_tick = now;
    }
    switch (part) {
    case inUpButton:
        wv_scroll(tab->host_tab_id, cx, cy, 0, SW_SCROLL_LINE_PX);
        pump_active_frame();
        break;
    case inDownButton:
        wv_scroll(tab->host_tab_id, cx, cy, 0, -SW_SCROLL_LINE_PX);
        pump_active_frame();
        break;
    case inPageUp:
        wv_scroll(tab->host_tab_id, cx, cy, 0, SW_SCROLL_PAGE_PX);
        pump_active_frame();
        break;
    case inPageDown:
        wv_scroll(tab->host_tab_id, cx, cy, 0, -SW_SCROLL_PAGE_PX);
        pump_active_frame();
        break;
    default:
        break;
    }
}

static void create_controls(void)
{
    static const char *kInitLabels[SW_TBTN_COUNT] = { "<", ">", "R", "H", "M" };
    static const short kInitIcons[SW_TBTN_COUNT] = {
        SW_ICON_BACK, SW_ICON_FWD, SW_ICON_RELOAD, SW_ICON_HOME, SW_ICON_AUDIO_ON
    };
    size_t count = sw_state_tab_count(&s_state);
    RGBColor saved_bg;
    Rect sr, pr, tr;
    int i;

    if (!s_win) return;
    SetPort(s_win);
    sw_apply_theme_bg(s_win_active, &saved_bg);

    for (i = 0; i < SW_TBTN_COUNT; ++i) {
        SwRect br;
        Rect cr;
        sw_toolbar_button_rect(&s_layout, i, &br);
        SetRect(&cr, (short)br.x, (short)br.y,
                (short)(br.x + br.w), (short)(br.y + br.h));
        s_tbtn[i] = NewControl(s_win, &cr, (ConstStr255Param)"\000", true, 0, 0, 1,
                               kSwBevelNormalProc,
                               (LONGINT)(kCtrlRefToolbarBase + i));
        if (s_tbtn[i] && sw_set_bevel_icon(s_tbtn[i], kInitIcons[i]) == noErr) {
            s_tbtn_is_bevel[i] = 1;
        } else {
            Str255 title;
            if (s_tbtn[i]) {
                DisposeControl(s_tbtn[i]);
                s_tbtn[i] = NULL;
            }
            s_tbtn_is_bevel[i] = 0;
            make_pstr(title, kInitLabels[i]);
            s_tbtn[i] = NewControl(s_win, &cr, title, true, 0, 0, 1,
                                   kControlPushButtonProc,
                                   (LONGINT)(kCtrlRefToolbarBase + i));
        }
        s_tbtn_enabled[i] = -1;
    }
    s_tbtn_loading = -1;
    s_tbtn_muted = -1;

    /* Native 16x16 chasing-arrows indicator (shown only while loading). */
    throbber_ctrl_rect(&tr);
    s_throbber = NewControl(s_win, &tr, (ConstStr255Param)"\000", false, 0, 0, 0,
                            kSwChasingArrowsProc, (LONGINT)kCtrlRefThrobber);
    s_throbber_vis = 0;

    /* Native small bevel button for New Tab ('+'). */
    {
        SwRect nr;
        Rect ncr;
        sw_new_tab_rect(&s_layout, count, &nr);
        SetRect(&ncr, (short)nr.x, (short)nr.y,
                (short)(nr.x + nr.w), (short)(nr.y + nr.h));
        s_newtab_btn = NewControl(s_win, &ncr, (ConstStr255Param)"\000",
                                  (count < SW_UI_MAX_TABS), 0, 0, 1,
                                  kSwBevelSmallProc, (LONGINT)kCtrlRefNewTab);
        if (s_newtab_btn && sw_set_bevel_icon(s_newtab_btn, SW_ICON_NEW_TAB) == noErr) {
            s_newtab_is_bevel = 1;
        } else {
            Str255 plus;
            if (s_newtab_btn) {
                DisposeControl(s_newtab_btn);
                s_newtab_btn = NULL;
            }
            s_newtab_is_bevel = 0;
            make_pstr(plus, "+");
            s_newtab_btn = NewControl(s_win, &ncr, plus,
                                      (count < SW_UI_MAX_TABS), 0, 0, 1,
                                      kControlPushButtonProc, (LONGINT)kCtrlRefNewTab);
        }
        s_newtab_count = (int)count;
        s_newtab_enabled = -1;
    }

    /* Native recessed status bar placard flush with left/bottom/growbox. */
    placard_ctrl_rect(&pr);
    s_placard = NewControl(s_win, &pr, (ConstStr255Param)"\000", true, 0, 0, 0,
                           kSwPlacardProc, (LONGINT)kCtrlRefPlacard);
    s_placard_active = -1;

    scrollbar_ctrl_rect(&sr);
    s_vscroll = NewControl(s_win, &sr, (ConstStr255Param)"\000", true,
                           SW_SCROLL_BAR_MID, SW_SCROLL_BAR_MIN, SW_SCROLL_BAR_MAX,
                           kControlScrollBarLiveProc, (LONGINT)kCtrlRefVScroll);
    if (!s_vscroll) {
        s_vscroll = NewControl(s_win, &sr, (ConstStr255Param)"\000", true,
                               SW_SCROLL_BAR_MID, SW_SCROLL_BAR_MIN, SW_SCROLL_BAR_MAX,
                               scrollBarProc, (LONGINT)kCtrlRefVScroll);
    }
    if (s_vscroll) {
        SetControlViewSize(s_vscroll, (LONGINT)SW_SCROLL_BAR_VIEW_SIZE);
    }
    s_vscroll_enabled = -1;
    s_scroll_prev_val = SW_SCROLL_BAR_MID;
    if (!s_scroll_upp) {
        s_scroll_upp = NewControlActionUPP(scroll_action_proc);
    }

    LabRestoreBackground(&saved_bg);
}

static void layout_controls(void)
{
    size_t count = sw_state_tab_count(&s_state);
    RGBColor saved_bg;
    int i;
    if (!s_win) return;
    SetPort(s_win);
    sw_apply_theme_bg(s_win_active, &saved_bg);
    for (i = 0; i < SW_TBTN_COUNT; ++i) {
        SwRect br;
        if (!s_tbtn[i]) continue;
        sw_toolbar_button_rect(&s_layout, i, &br);
        MoveControl(s_tbtn[i], (short)br.x, (short)br.y);
        SizeControl(s_tbtn[i], (short)br.w, (short)br.h);
    }
    if (s_throbber) {
        Rect tr;
        throbber_ctrl_rect(&tr);
        MoveControl(s_throbber, tr.left, tr.top);
        SizeControl(s_throbber, (short)(tr.right - tr.left), (short)(tr.bottom - tr.top));
    }
    if (s_newtab_btn && count < SW_UI_MAX_TABS) {
        SwRect nr;
        sw_new_tab_rect(&s_layout, count, &nr);
        MoveControl(s_newtab_btn, (short)nr.x, (short)nr.y);
        SizeControl(s_newtab_btn, (short)nr.w, (short)nr.h);
        s_newtab_count = (int)count;
    }
    if (s_placard) {
        Rect pr;
        placard_ctrl_rect(&pr);
        MoveControl(s_placard, pr.left, pr.top);
        SizeControl(s_placard, (short)(pr.right - pr.left), (short)(pr.bottom - pr.top));
    }
    if (s_vscroll) {
        Rect sr;
        scrollbar_ctrl_rect(&sr);
        MoveControl(s_vscroll, sr.left, sr.top);
        SizeControl(s_vscroll, (short)(sr.right - sr.left), (short)(sr.bottom - sr.top));
    }
    LabRestoreBackground(&saved_bg);
}

static void sync_controls(void)
{
    const SwTab *tab = sw_state_active_const(&s_state);
    size_t count = sw_state_tab_count(&s_state);
    int loading = (s_host_enabled && tab && tab->loading) ? 1 : 0;
    int muted = (s_host_enabled && tab && tab->muted) ? 1 : 0;
    int scroll_en = (s_win_active && s_host_enabled && tab && tab->host_tab_id != 0u) ? 1 : 0;
    int newtab_en = (s_win_active && count < SW_UI_MAX_TABS) ? 1 : 0;
    int throb_want = (s_win_active && loading) ? 1 : 0;
    int dirty = 0;
    int i;
    RGBColor saved_bg;

    if (!s_win) return;
    for (i = 0; i < SW_TBTN_COUNT; ++i) {
        int want_en = (s_win_active && toolbar_button_enabled(i)) ? 1 : 0;
        if (s_tbtn[i] && s_tbtn_enabled[i] != want_en) dirty = 1;
    }
    if (s_tbtn[SW_TBTN_RELOAD] && s_tbtn_loading != loading) dirty = 1;
    if (s_tbtn[SW_TBTN_MUTE] && s_tbtn_muted != muted) dirty = 1;
    if (s_vscroll && s_vscroll_enabled != scroll_en) dirty = 1;
    if (s_placard && s_placard_active != s_win_active) dirty = 1;
    if (s_newtab_btn && (s_newtab_count != (int)count || s_newtab_enabled != newtab_en)) dirty = 1;
    if (s_throbber && s_throbber_vis != throb_want) dirty = 1;
    if (!dirty) return;

    SetPort(s_win);
    sw_apply_theme_bg(s_win_active, &saved_bg);
    for (i = 0; i < SW_TBTN_COUNT; ++i) {
        int want_en = (s_win_active && toolbar_button_enabled(i)) ? 1 : 0;
        if (!s_tbtn[i]) continue;
        if (i == SW_TBTN_RELOAD && s_tbtn_loading != loading) {
            if (s_tbtn_is_bevel[i]) {
                Rect r = (**s_tbtn[i]).contrlRect;
                (void)sw_set_bevel_icon(s_tbtn[i], loading ? SW_ICON_STOP : SW_ICON_RELOAD);
                InvalRect(&r);
            } else {
                Str255 title;
                make_pstr(title, loading ? "X" : "R");
                SetControlTitle(s_tbtn[i], title);
            }
            s_tbtn_loading = loading;
        } else if (i == SW_TBTN_MUTE && s_tbtn_muted != muted) {
            if (s_tbtn_is_bevel[i]) {
                Rect r = (**s_tbtn[i]).contrlRect;
                (void)sw_set_bevel_icon(s_tbtn[i], muted ? SW_ICON_AUDIO_OFF : SW_ICON_AUDIO_ON);
                InvalRect(&r);
            } else {
                Str255 title;
                make_pstr(title, muted ? "U" : "M");
                SetControlTitle(s_tbtn[i], title);
            }
            s_tbtn_muted = muted;
        }
        if (s_tbtn_enabled[i] != want_en) {
            HiliteControl(s_tbtn[i], want_en ? 0 : 255);
            s_tbtn_enabled[i] = want_en;
        }
    }
    if (s_throbber && s_throbber_vis != throb_want) {
        if (throb_want) ShowControl(s_throbber);
        else HideControl(s_throbber);
        s_throbber_vis = throb_want;
    }
    if (s_newtab_btn) {
        if (s_newtab_count != (int)count) {
            if (count < SW_UI_MAX_TABS) {
                SwRect nr;
                sw_new_tab_rect(&s_layout, count, &nr);
                MoveControl(s_newtab_btn, (short)nr.x, (short)nr.y);
                SizeControl(s_newtab_btn, (short)nr.w, (short)nr.h);
                ShowControl(s_newtab_btn);
            } else {
                HideControl(s_newtab_btn);
            }
            s_newtab_count = (int)count;
        }
        if (s_newtab_enabled != newtab_en) {
            HiliteControl(s_newtab_btn, newtab_en ? 0 : 255);
            s_newtab_enabled = newtab_en;
        }
    }
    if (s_placard && s_placard_active != s_win_active) {
        HiliteControl(s_placard, s_win_active ? 0 : 255);
        s_placard_active = s_win_active;
    }
    if (s_vscroll && s_vscroll_enabled != scroll_en) {
        HiliteControl(s_vscroll, scroll_en ? 0 : 255);
        s_vscroll_enabled = scroll_en;
    }
    LabRestoreBackground(&saved_bg);
}

static void sw_current_palette(SwThemePalette *out)
{
    sw_derive_theme_palette(LabSurface(), LabText(), s_win_active, out);
}

static void draw_toolbar(const SwThemePalette *pal)
{
    SwRect ur;
    Rect tb_r, fr;
    RGBColor saved_bg;

    SetRect(&tb_r, 0, 0, (short)s_layout.win_w, (short)(SW_TOOLBAR_H - 1));
    sw_apply_theme_bg(s_win_active, &saved_bg);
    EraseRect(&tb_r);
    LabRestoreBackground(&saved_bg);
    boxFill(0, (short)(SW_TOOLBAR_H - 1), (short)s_layout.win_w, 1, pal->separator);

    /* Classic OS 9 sunken URL bar + optional focus ring. */
    sw_url_bar_rect(&s_layout, &ur);
    SetRect(&fr, (short)ur.x, (short)ur.y, (short)(ur.x + ur.w), (short)(ur.y + ur.h));
    boxFill((short)ur.x, (short)ur.y, (short)ur.w, (short)ur.h, paper);
    sw_apply_theme_bg(s_win_active, &saved_bg);
    if (DrawThemeEditTextFrame(&fr, s_win_active ? kThemeStateActive : kThemeStateInactive) != 0) {
        ForeColor(blackColor);
        FrameRect(&fr);
    }
    if (s_win_active && s_url_focused) {
        Rect focus_r = fr;
        InsetRect(&focus_r, -2, -2);
        (void)DrawThemeFocusRect(&focus_r, true);
    }
    LabRestoreBackground(&saved_bg);

    if (s_url_te) {
        url_setup_font();
        TEUpdate(&s_url_view, s_url_te);
    }
}

static void draw_tabstrip(const SwThemePalette *pal)
{
    size_t count = sw_state_tab_count(&s_state);
    size_t i;

    boxFill(0, (short)s_layout.tabstrip.y,
            (short)s_layout.win_w, (short)(SW_TABSTRIP_H - 1), pal->trough);
    boxFill(0, (short)(s_layout.tabstrip.y + SW_TABSTRIP_H - 1),
            (short)s_layout.win_w, 1, pal->separator);

    for (i = 0; i < count; ++i) {
        SwRect tr, cr;
        int is_act = ((int)i == s_state.active_idx);
        unsigned long tbody = is_act ? pal->tab_active : pal->tab_inactive;
        char lbl[96];

        sw_tab_rect(&s_layout, count, i, &tr, &cr);
        if (is_act) {
            Rect tab_r;
            RGBColor saved_bg;
            SetRect(&tab_r, (short)tr.x, (short)tr.y,
                    (short)(tr.x + tr.w), (short)(tr.y + tr.h));
            sw_apply_theme_bg(s_win_active, &saved_bg);
            EraseRect(&tab_r);
            LabRestoreBackground(&saved_bg);
        } else {
            boxFill((short)tr.x, (short)tr.y, (short)tr.w, (short)tr.h, tbody);
        }
        /* Theme-proportional top/left highlight and right/bottom border. */
        boxFill((short)tr.x, (short)tr.y, (short)tr.w, 1, pal->lo_edge);
        boxFill((short)tr.x, (short)tr.y, 1, (short)tr.h, pal->lo_edge);
        boxFill((short)(tr.x + tr.w - 1), (short)tr.y, 1, (short)tr.h, pal->lo_edge);
        boxFill((short)(tr.x + 1), (short)(tr.y + 1), (short)(tr.w - 2), 1, pal->hi_edge);
        boxFill((short)(tr.x + 1), (short)(tr.y + 1), 1, (short)(tr.h - 2), pal->hi_edge);
        if (is_act) {
            /* Open the active tab's bottom seam onto the viewport/surface. */
            Rect seam_r;
            RGBColor saved_bg;
            SetRect(&seam_r, (short)(tr.x + 1), (short)(tr.y + tr.h - 1),
                    (short)(tr.x + tr.w - 1), (short)(tr.y + tr.h));
            sw_apply_theme_bg(s_win_active, &saved_bg);
            EraseRect(&seam_r);
            LabRestoreBackground(&saved_bg);
        } else {
            boxFill((short)tr.x, (short)(tr.y + tr.h - 1), (short)tr.w, 1, pal->separator);
        }

        /* Draw label with srcOr so Kaleidoscope textures show cleanly through. */
        font(9, is_act ? bold : normal, is_act ? pal->text_active : pal->text_inactive);
        TextMode(srcOr);
        sw_tab_label(&s_state.tabs[i], lbl, sizeof(lbl));
        clipped(tr.x + 7, tr.y + 14, tr.w - 25, lbl);

        /* Clean minimal close 'x' glyph (subtle bevel border only on active tab). */
        if (is_act) {
            boxFill((short)cr.x, (short)cr.y, (short)cr.w, 1, pal->lo_edge);
            boxFill((short)cr.x, (short)cr.y, 1, (short)cr.h, pal->lo_edge);
            boxFill((short)cr.x, (short)(cr.y + cr.h - 1), (short)cr.w, 1, pal->hi_edge);
            boxFill((short)(cr.x + cr.w - 1), (short)cr.y, 1, (short)cr.h, pal->hi_edge);
        }
        color(pal->close_glyph);
        MoveTo((short)(cr.x + 3), (short)(cr.y + 3));
        LineTo((short)(cr.x + 7), (short)(cr.y + 7));
        MoveTo((short)(cr.x + 7), (short)(cr.y + 3));
        LineTo((short)(cr.x + 3), (short)(cr.y + 7));
    }

    if (!s_newtab_btn && count < SW_UI_MAX_TABS) {
        SwRect nr;
        sw_new_tab_rect(&s_layout, count, &nr);
        bevel((short)nr.x, (short)nr.y, (short)nr.w, (short)nr.h, pal->tab_active, 0);
        font(10, bold, pal->text_active);
        TextMode(srcOr);
        label(nr.x + 6, nr.y + 13, "+");
    }
}

static void draw_statusbar_text(const SwThemePalette *pal)
{
    char status[256];
    RGBColor tc;
    unsigned long fg;
    ThemeTextColor tck = s_win_active ? kThemeTextColorPlacardActive
                                      : kThemeTextColorPlacardInactive;

    if (GetThemeTextColor(tck, 32, true, &tc) == 0) {
        fg = ((unsigned long)(tc.red >> 8) << 16) |
             ((unsigned long)(tc.green >> 8) << 8) |
             (unsigned long)(tc.blue >> 8);
    } else {
        fg = s_win_active ? pal->text_active : pal->text_inactive;
    }

    sw_format_status(&s_state, s_host_enabled, active_override(), status, sizeof(status));
    font(9, normal, fg);
    TextMode(srcOr);
    clipped(6, s_layout.statusbar.y + 11, s_layout.statusbar.w - 12, status);
}

static void draw_viewport(void)
{
    const SwTab *tab = sw_state_active_const(&s_state);
    unsigned long bg = LabSurface();
    unsigned long fg = LabText();
    Rect clip_r;
    RgnHandle saved_clip = NewRgn();

    if (!saved_clip) return;
    GetClip(saved_clip);
    SetRect(&clip_r, (short)s_layout.viewport.x, (short)s_layout.viewport.y,
            (short)(s_layout.viewport.x + s_layout.viewport.w),
            (short)(s_layout.viewport.y + s_layout.viewport.h));
    ClipRect(&clip_r);

    if (s_host_enabled && tab && tab->frame_ready && s_gw) {
        PixMapHandle pm = GetGWorldPixMap(s_gw);
        if (pm && LockPixels(pm)) {
            blit_viewport_locked(pm, tab);
            UnlockPixels(pm);
        }
    } else if (!s_host_enabled) {
        int cx = s_layout.viewport.x + 28;
        int cy = s_layout.viewport.y + 44;
        int card_w = s_layout.viewport.w - 56;
        if (card_w > 460) card_w = 460;
        if (card_w < 200) card_w = s_layout.viewport.w - 20;
        boxFill((short)s_layout.viewport.x, (short)s_layout.viewport.y,
                (short)s_layout.viewport.w, (short)s_layout.viewport.h, 0xEAECEFu);
        bevel((short)cx, (short)cy, (short)card_w, 108, bg, 0);
        font(12, bold, ink);
        label(cx + 16, cy + 28, "SheepWeb");
        font(10, normal, fg);
        clipped(cx + 16, cy + 52, card_w - 32,
                "Host Web Service disabled. Enable WebView in SheepStation.");
        font(9, normal, muted);
        clipped(cx + 16, cy + 74, card_w - 32,
                "Once enabled (NS_WEBVIEW=1), relaunch SheepWeb to browse live pages.");
    } else {
        char msg[160];
        boxFill((short)s_layout.viewport.x, (short)s_layout.viewport.y,
                (short)s_layout.viewport.w, (short)s_layout.viewport.h, paper);
        font(10, normal, muted);
        if (tab && tab->url[0]) {
            snprintf(msg, sizeof(msg), "Connecting to %.140s...", tab->url);
        } else {
            strcpy(msg, "Waiting for frame...");
        }
        clipped(s_layout.viewport.x + 20, s_layout.viewport.y + 36,
                s_layout.viewport.w - 40, msg);
    }

    SetClip(saved_clip);
    DisposeRgn(saved_clip);
}

static void draw_window(void)
{
    SwThemePalette pal;
    RGBColor saved_bg;
    RgnHandle saved_clip;
    if (!s_win) return;
    SetPort(s_win);
    sw_current_palette(&pal);
    draw_toolbar(&pal);
    draw_tabstrip(&pal);
    draw_viewport();
    if (!s_vscroll) {
        boxFill((short)s_layout.scrollbar.x, (short)s_layout.scrollbar.y,
                (short)s_layout.scrollbar.w, (short)s_layout.scrollbar.h, pal.tab_active);
    }
    if (!s_placard) {
        boxFill((short)s_layout.statusbar.x, (short)s_layout.statusbar.y,
                (short)s_layout.statusbar.w, (short)s_layout.statusbar.h, pal.tab_active);
        boxFill(0, (short)s_layout.statusbar.y,
                (short)s_layout.statusbar.w, 1, pal.separator);
    }
    sw_apply_theme_bg(s_win_active, &saved_bg);
    DrawControls(s_win);
    LabRestoreBackground(&saved_bg);
    draw_statusbar_text(&pal);

    /* Clip DrawGrowIcon strictly to the 15x15 grow box so Classic Mac OS never
       strokes full-window lines across the toolbar, tab strip, or status bar. */
    saved_clip = NewRgn();
    if (saved_clip) {
        Rect grow_r;
        GetClip(saved_clip);
        SetRect(&grow_r,
                (short)s_layout.growbox.x,
                (short)s_layout.growbox.y,
                (short)s_layout.win_w,
                (short)s_layout.win_h);
        ClipRect(&grow_r);
        ForeColor(blackColor);
        BackColor(whiteColor);
        DrawGrowIcon(s_win);
        SetClip(saved_clip);
        DisposeRgn(saved_clip);
    }
}

/* ---- Window & menu sync ---- */

static void sync_window_title(void)
{
    char title[128];
    Str255 p;
    if (!s_win) return;
    sw_window_title(sw_state_active_const(&s_state), title, sizeof(title));
    make_pstr(p, title);
    SetWTitle(s_win, p);
}

static void sync_window_menu(void)
{
    short n, i;
    size_t count = sw_state_tab_count(&s_state);
    if (!s_menu_win) return;
    n = CountMItems(s_menu_win);
    while (n > 0) {
        DeleteMenuItem(s_menu_win, n);
        n--;
    }
    for (i = 0; (size_t)i < count; ++i) {
        char lbl[96];
        Str255 p;
        sw_tab_label(&s_state.tabs[i], lbl, sizeof(lbl));
        make_pstr(p, lbl);
        AppendMenu(s_menu_win, (ConstStr255Param)"\001 ");
        SetMenuItemText(s_menu_win, (short)(i + 1), p);
        CheckItem(s_menu_win, (short)(i + 1), ((int)i == s_state.active_idx));
    }
}

static void sync_menus_before_open(void)
{
    const SwTab *tab = sw_state_active_const(&s_state);
    int has_sel = (s_url_focused && s_url_te &&
                   (**s_url_te).selStart < (**s_url_te).selEnd);
    LONGINT off = 0;
    int can_paste = (s_url_focused && GetScrap(NULL, 'TEXT', &off) > 0);

    if (s_menu_file) {
        if (sw_state_tab_count(&s_state) < SW_UI_MAX_TABS) EnableItem(s_menu_file, FILE_NEW_TAB);
        else DisableItem(s_menu_file, FILE_NEW_TAB);
        if (tab) EnableItem(s_menu_file, FILE_CLOSE_TAB);
        else DisableItem(s_menu_file, FILE_CLOSE_TAB);
    }
    if (s_menu_edit) {
        int web_edit = (!s_url_focused && s_host_enabled && tab && tab->host_tab_id != 0u);
        DisableItem(s_menu_edit, EDIT_UNDO);
        if (has_sel || web_edit) {
            EnableItem(s_menu_edit, EDIT_CUT);
            EnableItem(s_menu_edit, EDIT_COPY);
        } else {
            DisableItem(s_menu_edit, EDIT_CUT);
            DisableItem(s_menu_edit, EDIT_COPY);
        }
        if (has_sel) EnableItem(s_menu_edit, EDIT_CLEAR);
        else DisableItem(s_menu_edit, EDIT_CLEAR);
        if (can_paste || web_edit) EnableItem(s_menu_edit, EDIT_PASTE);
        else DisableItem(s_menu_edit, EDIT_PASTE);
        if (s_url_focused || web_edit) EnableItem(s_menu_edit, EDIT_SELECT_ALL);
        else DisableItem(s_menu_edit, EDIT_SELECT_ALL);
    }
    if (s_menu_view) {
        if (s_host_enabled && tab) {
            EnableItem(s_menu_view, VIEW_RELOAD);
            if (tab->loading) EnableItem(s_menu_view, VIEW_STOP);
            else DisableItem(s_menu_view, VIEW_STOP);
            EnableItem(s_menu_view, VIEW_ZOOM_IN);
            EnableItem(s_menu_view, VIEW_ZOOM_OUT);
            EnableItem(s_menu_view, VIEW_ZOOM_RESET);
            EnableItem(s_menu_view, VIEW_MUTE);
            CheckItem(s_menu_view, VIEW_MUTE, tab->muted ? true : false);
        } else {
            DisableItem(s_menu_view, VIEW_RELOAD);
            DisableItem(s_menu_view, VIEW_STOP);
            DisableItem(s_menu_view, VIEW_ZOOM_IN);
            DisableItem(s_menu_view, VIEW_ZOOM_OUT);
            DisableItem(s_menu_view, VIEW_ZOOM_RESET);
            DisableItem(s_menu_view, VIEW_MUTE);
        }
    }
    if (s_menu_hist) {
        if (s_host_enabled && tab && tab->can_back) EnableItem(s_menu_hist, HIST_BACK);
        else DisableItem(s_menu_hist, HIST_BACK);
        if (s_host_enabled && tab && tab->can_fwd) EnableItem(s_menu_hist, HIST_FWD);
        else DisableItem(s_menu_hist, HIST_FWD);
        if (s_host_enabled && tab) EnableItem(s_menu_hist, HIST_HOME);
        else DisableItem(s_menu_hist, HIST_HOME);
    }
    sync_window_menu();
}

static void setup_menus(void)
{
    size_t i;
    s_menu_apple = NewMenu(MENU_APPLE, (ConstStr255Param)"\001\024");
    AppendMenu(s_menu_apple, (ConstStr255Param)"\021About SheepWeb...");
    AppendMenu(s_menu_apple, (ConstStr255Param)"\002(-");
    AppendResMenu(s_menu_apple, 'DRVR');
    InsertMenu(s_menu_apple, 0);

    s_menu_file = NewMenu(MENU_FILE, (ConstStr255Param)"\004File");
    AppendMenu(s_menu_file, (ConstStr255Param)"\011New Tab/T");
    AppendMenu(s_menu_file, (ConstStr255Param)"\022Open Location.../L");
    AppendMenu(s_menu_file, (ConstStr255Param)"\013Close Tab/W");
    AppendMenu(s_menu_file, (ConstStr255Param)"\002(-");
    AppendMenu(s_menu_file, (ConstStr255Param)"\006Quit/Q");
    InsertMenu(s_menu_file, 0);

    s_menu_edit = NewMenu(MENU_EDIT, (ConstStr255Param)"\004Edit");
    AppendMenu(s_menu_edit, (ConstStr255Param)"\006Undo/Z");
    AppendMenu(s_menu_edit, (ConstStr255Param)"\002(-");
    AppendMenu(s_menu_edit, (ConstStr255Param)"\005Cut/X");
    AppendMenu(s_menu_edit, (ConstStr255Param)"\006Copy/C");
    AppendMenu(s_menu_edit, (ConstStr255Param)"\007Paste/V");
    AppendMenu(s_menu_edit, (ConstStr255Param)"\005Clear");
    AppendMenu(s_menu_edit, (ConstStr255Param)"\002(-");
    AppendMenu(s_menu_edit, (ConstStr255Param)"\014Select All/A");
    InsertMenu(s_menu_edit, 0);

    s_menu_view = NewMenu(MENU_VIEW, (ConstStr255Param)"\004View");
    AppendMenu(s_menu_view, (ConstStr255Param)"\010Reload/R");
    AppendMenu(s_menu_view, (ConstStr255Param)"\006Stop/.");
    AppendMenu(s_menu_view, (ConstStr255Param)"\002(-");
    AppendMenu(s_menu_view, (ConstStr255Param)"\011Zoom In/+");
    AppendMenu(s_menu_view, (ConstStr255Param)"\012Zoom Out/-");
    AppendMenu(s_menu_view, (ConstStr255Param)"\015Actual Size/0");
    AppendMenu(s_menu_view, (ConstStr255Param)"\002(-");
    AppendMenu(s_menu_view, (ConstStr255Param)"\014Mute Audio/M");
    InsertMenu(s_menu_view, 0);

    s_menu_hist = NewMenu(MENU_HISTORY, (ConstStr255Param)"\007History");
    AppendMenu(s_menu_hist, (ConstStr255Param)"\006Back/[");
    AppendMenu(s_menu_hist, (ConstStr255Param)"\011Forward/]");
    AppendMenu(s_menu_hist, (ConstStr255Param)"\002(-");
    AppendMenu(s_menu_hist, (ConstStr255Param)"\004Home");
    InsertMenu(s_menu_hist, 0);

    s_menu_bmark = NewMenu(MENU_BOOKMARKS, (ConstStr255Param)"\011Bookmarks");
    for (i = 0; i < SW_BOOKMARK_COUNT; ++i) {
        const SwBookmark *bm = sw_bookmark(i);
        Str255 p;
        make_pstr(p, bm->title);
        AppendMenu(s_menu_bmark, (ConstStr255Param)"\001 ");
        SetMenuItemText(s_menu_bmark, (short)(i + 1u), p);
    }
    InsertMenu(s_menu_bmark, 0);

    s_menu_win = NewMenu(MENU_WINDOW, (ConstStr255Param)"\006Window");
    InsertMenu(s_menu_win, 0);

    {
        MenuHandle help_mh = NULL;
        if (HMGetHelpMenuHandle(&help_mh) == noErr && help_mh != NULL) {
            short orig = CountMItems(help_mh);
            short sep = (orig > 0) ? 1 : 0;
            short idx = (short)(orig + 1);
            s_os_help_menu = help_mh;
            s_os_help_menu_id = (*help_mh)->menuID;
            s_os_help_first_added = idx;
            if (sep) {
                AppendMenu(help_mh, (ConstStr255Param)"\002(-");
                idx++;
            }
            AppendMenu(help_mh, (ConstStr255Param)"\001 ");
            SetMenuItemText(help_mh, idx, (ConstStr255Param)"\021About SheepWeb...");
            s_os_help_about_item = idx;
            s_os_help_added_count = (short)(sep + 1);
        } else {
            s_menu_help = NewMenu(MENU_HELP, (ConstStr255Param)"\004Help");
            AppendMenu(s_menu_help, (ConstStr255Param)"\021About SheepWeb...");
            InsertMenu(s_menu_help, 0);
        }
    }

    DrawMenuBar();
}

/* ---- Tab & navigation actions ---- */

static void open_new_tab_url_len(const char *url, size_t url_len)
{
    char norm[WV_MAX_URL_LEN + 1u];
    size_t nlen = 0u;
    uint16_t hid = 0u;
    SwTab *old_tab;
    int idx;
    SwUrlStatus ust;

    if (sw_state_tab_count(&s_state) >= SW_UI_MAX_TABS) {
        set_status_override("Maximum 4 tabs open", 180u);
        return;
    }

    ust = sw_normalize_url(url, url_len, norm, sizeof(norm), &nlen);
    if (ust != SW_URL_OK) {
        set_status_override(sw_url_status_text(ust), 240u);
        return;
    }

    old_tab = sw_state_active(&s_state);
    if (old_tab && old_tab->host_tab_id != 0u) {
        wv_set_visible(old_tab->host_tab_id, 0);
    }
    if (s_host_enabled) {
        hid = wv_open_tab(s_layout.viewport.w, s_layout.viewport.h, norm);
    }
    idx = sw_state_add_tab(&s_state, hid, norm);
    if (idx < 0) {
        if (hid != 0u) wv_close_tab(hid);
        return;
    }
    if (hid != 0u) {
        wv_set_visible(hid, window_is_collapsed() ? 0 : 1);
    }
    s_last_visible_sent = window_is_collapsed() ? 0 : 1;
    blur_url_bar();
    sync_url_bar_from_tab();
    sync_window_title();
    sync_window_menu();
    sync_controls();
    inval_chrome();
    inval_viewport();
}

static void open_new_tab_url(const char *url)
{
    open_new_tab_url_len(url, url ? strlen(url) : 0u);
}

static void navigate_active_url(const char *raw_url, size_t raw_len)
{
    char norm[WV_MAX_URL_LEN + 1u];
    size_t nlen = 0u;
    SwUrlStatus ust = sw_normalize_url(raw_url, raw_len, norm, sizeof(norm), &nlen);
    SwTab *tab = sw_state_active(&s_state);

    if (ust != SW_URL_OK) {
        set_status_override(sw_url_status_text(ust), 240u);
        return;
    }
    if (!tab) {
        open_new_tab_url_len(norm, nlen);
        return;
    }

    strncpy(tab->url, norm, sizeof(tab->url) - 1u);
    tab->url[sizeof(tab->url) - 1u] = '\0';
    tab->hover[0] = '\0';
    if (s_host_enabled) {
        if (tab->host_tab_id == 0u) {
            tab->host_tab_id = wv_open_tab(s_layout.viewport.w, s_layout.viewport.h, norm);
            if (tab->host_tab_id != 0u) {
                wv_set_visible(tab->host_tab_id, window_is_collapsed() ? 0 : 1);
            }
        } else {
            (void)wv_navigate(tab->host_tab_id, norm, nlen);
        }
        tab->loading = 1u;
        tab->progress = 0u;
    }
    blur_url_bar();
    sync_url_bar_from_tab();
    sync_window_title();
    sync_controls();
    inval_chrome();
    inval_viewport();
}

static void select_tab_at(int idx)
{
    SwTab *old_tab;
    SwTab *new_tab;
    if (idx == s_state.active_idx) return;
    old_tab = sw_state_active(&s_state);
    if (!sw_state_select_tab(&s_state, idx)) return;
    if (old_tab && old_tab->host_tab_id != 0u) {
        wv_set_visible(old_tab->host_tab_id, 0);
    }
    new_tab = sw_state_active(&s_state);
    if (new_tab) {
        new_tab->frame_seq = 0u;
        if (s_host_enabled && new_tab->host_tab_id != 0u) {
            wv_resize(new_tab->host_tab_id, s_layout.viewport.w, s_layout.viewport.h);
            wv_set_visible(new_tab->host_tab_id, window_is_collapsed() ? 0 : 1);
        }
    }
    sync_url_bar_from_tab();
    sync_window_title();
    sync_window_menu();
    sync_controls();
    inval_chrome();
    inval_viewport();
}

static void close_tab_at(int idx)
{
    SwTab *next_tab;
    uint16_t old_hid = 0u;
    if (idx < 0 || idx >= (int)SW_UI_MAX_TABS || !s_state.tabs[idx].occupied) return;
    old_hid = s_state.tabs[idx].host_tab_id;
    if (old_hid != 0u) wv_close_tab(old_hid);
    (void)sw_state_close_tab(&s_state, idx);
    if (sw_state_tab_count(&s_state) == 0u) {
        s_done = 1;
        return;
    }
    next_tab = sw_state_active(&s_state);
    if (next_tab) {
        next_tab->frame_seq = 0u;
        if (s_host_enabled && next_tab->host_tab_id != 0u) {
            wv_resize(next_tab->host_tab_id, s_layout.viewport.w, s_layout.viewport.h);
            wv_set_visible(next_tab->host_tab_id, window_is_collapsed() ? 0 : 1);
        }
    }
    sync_url_bar_from_tab();
    sync_window_title();
    sync_window_menu();
    sync_controls();
    inval_chrome();
    inval_viewport();
}

static void draw_about_dialog(WindowPtr dlg, short sw, short sh)
{
    Rect bg_r, icon_r;
    RGBColor saved_bg;
    unsigned long fg = LabText();

    SetRect(&bg_r, 0, 0, sw, sh);
    sw_apply_theme_bg(1, &saved_bg);
    EraseRect(&bg_r);
    SetRect(&icon_r, 18, 18, 50, 50);
    (void)PlotIconID(&icon_r, 0, 0, 128);
    font(12, bold, fg);
    TextMode(srcOr);
    label(62, 34, "SheepWeb 1.0.0");
    font(9, normal, fg);
    TextMode(srcOr);
    label(62, 52, "Classic Mac OS 9 Platinum Web Browser");
    label(62, 68, "Protocol: SHEEP-WEBVIEW v1.0");
    DrawControls(dlg);
    LabRestoreBackground(&saved_bg);
}

static void show_about_dialog(void)
{
    /* Native Platinum modal window with icon 128 and Control Manager OK button. */
    Rect r, ok_r;
    short sw = 320, sh = 128;
    Rect scr = qd.screenBits.bounds;
    WindowPtr dlg;
    ControlHandle ok_btn;
    EventRecord ev;
    int close_dlg = 0;

    SetRect(&r, (short)((scr.right - sw) / 2), (short)((scr.bottom - sh) / 2),
            (short)((scr.right + sw) / 2), (short)((scr.bottom + sh) / 2));
    dlg = NewCWindow(NULL, &r, (ConstStr255Param)"\016About SheepWeb",
                     true, dBoxProc, (WindowPtr)-1L, false, 0);
    if (!dlg) return;
    (void)SetThemeWindowBackground(dlg, kThemeBrushDialogBackgroundActive, false);
    SetPort(dlg);
    SetRect(&ok_r, (short)(sw - 84), (short)(sh - 34), (short)(sw - 16), (short)(sh - 14));
    {
        RGBColor saved_bg;
        sw_apply_theme_bg(1, &saved_bg);
        ok_btn = NewControl(dlg, &ok_r, (ConstStr255Param)"\002OK",
                            true, 0, 0, 1, kControlPushButtonProc, 1);
        LabRestoreBackground(&saved_bg);
    }
    while (!close_dlg) {
        if (!WaitNextEvent(everyEvent, &ev, 30, NULL)) continue;
        switch (ev.what) {
        case updateEvt:
            if ((WindowPtr)ev.message == dlg) {
                BeginUpdate(dlg);
                SetPort(dlg);
                draw_about_dialog(dlg, sw, sh);
                EndUpdate(dlg);
            } else if ((WindowPtr)ev.message == s_win) {
                BeginUpdate(s_win);
                draw_window();
                EndUpdate(s_win);
            }
            break;
        case kHighLevelEvent:
            AEProcessAppleEvent(&ev);
            if (s_done) close_dlg = 1;
            break;
        case mouseDown: {
            WindowPtr hit = NULL;
            short part = FindWindow(ev.where, &hit);
            if (hit == dlg && part == inContent) {
                Point local = ev.where;
                ControlHandle hc = NULL;
                short cpart;
                SetPort(dlg);
                GlobalToLocal(&local);
                cpart = FindControl(local, dlg, &hc);
                if (cpart != 0 && hc == ok_btn) {
                    RGBColor saved_bg;
                    sw_apply_theme_bg(1, &saved_bg);
                    cpart = TrackControl(hc, local, NULL);
                    LabRestoreBackground(&saved_bg);
                    if (cpart != 0) close_dlg = 1;
                } else if (!ok_btn && PtInRect(local, &dlg->portRect)) {
                    close_dlg = 1;
                }
            }
            break;
        }
        case keyDown: {
            unsigned char ch = (unsigned char)(ev.message & charCodeMask);
            if ((ev.modifiers & cmdKey) && (ch == 'q' || ch == 'Q')) {
                s_done = 1;
                close_dlg = 1;
            } else if (ch == 0x0Du || ch == 0x03u || ch == 0x1Bu || ch == 0x20u) {
                close_dlg = 1;
            }
            break;
        }
        default:
            break;
        }
    }
    DisposeWindow(dlg);
    if (s_win) {
        SetPort(s_win);
        inval_chrome();
        inval_viewport();
    }
}

/* ---- Resize helper ---- */

static void apply_window_resize(int new_w, int new_h)
{
    SwTab *tab;
    if (!s_win) return;
    if (new_w < SW_MIN_WIN_W) new_w = SW_MIN_WIN_W;
    if (new_h < SW_MIN_WIN_H) new_h = SW_MIN_WIN_H;

    SizeWindow(s_win, (short)new_w, (short)new_h, true);
    sw_compute_layout(new_w, new_h, &s_layout);
    layout_url_te();
    layout_controls();
    ensure_viewport_gworld(s_layout.viewport.w, s_layout.viewport.h);

    tab = sw_state_active(&s_state);
    if (s_host_enabled && tab && tab->host_tab_id != 0u) {
        tab->frame_seq = 0u;
        wv_resize(tab->host_tab_id, s_layout.viewport.w, s_layout.viewport.h);
    }
    inval_chrome();
    inval_viewport();
}

/* ---- Toolbar / scroll button clicks ---- */

static void run_toolbar_button(int idx)
{
    SwTab *tab = sw_state_active(&s_state);
    if (!s_host_enabled || !tab) return;
    switch (idx) {
    case SW_TBTN_BACK:   wv_nav_action(tab->host_tab_id, WV_NAV_BACK); break;
    case SW_TBTN_FWD:    wv_nav_action(tab->host_tab_id, WV_NAV_FORWARD); break;
    case SW_TBTN_RELOAD: wv_nav_action(tab->host_tab_id, tab->loading ? WV_NAV_STOP : WV_NAV_RELOAD); break;
    case SW_TBTN_HOME:   navigate_active_url(sw_home_url(), strlen(sw_home_url())); break;
    case SW_TBTN_MUTE:   wv_nav_action(tab->host_tab_id, WV_NAV_MUTE_TOGGLE); break;
    default: break;
    }
}

/* ---- Menu dispatch ---- */

static void handle_menu_choice(long choice)
{
    short menu_id = (short)(choice >> 16);
    short item = (short)(choice & 0xFFFF);
    SwTab *tab = sw_state_active(&s_state);

    HiliteMenu(0);
    if (menu_id == MENU_APPLE) {
        if (item == APPLE_ABOUT) {
            show_about_dialog();
        } else if (item > 2) {
            Str255 name;
            GetMenuItemText(s_menu_apple, item, name);
            OpenDeskAcc(name);
        }
    } else if (menu_id == MENU_FILE) {
        switch (item) {
        case FILE_NEW_TAB:   open_new_tab_url(sw_home_url()); break;
        case FILE_OPEN_LOC:  focus_url_bar(1); break;
        case FILE_CLOSE_TAB: close_tab_at(s_state.active_idx); break;
        case FILE_QUIT:      s_done = 1; break;
        default: break;
        }
    } else if (menu_id == MENU_EDIT) {
        if (s_url_focused) {
            url_edit_command(item);
        } else if (s_host_enabled && tab && tab->host_tab_id != 0u) {
            switch (item) {
            case EDIT_CUT:
                wv_key(tab->host_tab_id, WV_KEY_DOWN, cmdKey, 0x07u, 'x');
                wv_key(tab->host_tab_id, WV_KEY_UP, cmdKey, 0x07u, 'x');
                break;
            case EDIT_COPY:
                wv_key(tab->host_tab_id, WV_KEY_DOWN, cmdKey, 0x08u, 'c');
                wv_key(tab->host_tab_id, WV_KEY_UP, cmdKey, 0x08u, 'c');
                break;
            case EDIT_PASTE:
                wv_key(tab->host_tab_id, WV_KEY_DOWN, cmdKey, 0x09u, 'v');
                wv_key(tab->host_tab_id, WV_KEY_UP, cmdKey, 0x09u, 'v');
                break;
            case EDIT_SELECT_ALL:
                wv_key(tab->host_tab_id, WV_KEY_DOWN, cmdKey, 0x00u, 'a');
                wv_key(tab->host_tab_id, WV_KEY_UP, cmdKey, 0x00u, 'a');
                break;
            default: break;
            }
        }
    } else if (menu_id == MENU_VIEW) {
        if (!s_host_enabled || !tab) return;
        switch (item) {
        case VIEW_RELOAD:     wv_nav_action(tab->host_tab_id, WV_NAV_RELOAD); break;
        case VIEW_STOP:       wv_nav_action(tab->host_tab_id, WV_NAV_STOP); break;
        case VIEW_ZOOM_IN:    wv_nav_action(tab->host_tab_id, WV_NAV_ZOOM_IN); break;
        case VIEW_ZOOM_OUT:   wv_nav_action(tab->host_tab_id, WV_NAV_ZOOM_OUT); break;
        case VIEW_ZOOM_RESET: wv_nav_action(tab->host_tab_id, WV_NAV_ZOOM_RESET); break;
        case VIEW_MUTE:       wv_nav_action(tab->host_tab_id, WV_NAV_MUTE_TOGGLE); break;
        default: break;
        }
    } else if (menu_id == MENU_HISTORY) {
        switch (item) {
        case HIST_BACK: if (s_host_enabled && tab) wv_nav_action(tab->host_tab_id, WV_NAV_BACK); break;
        case HIST_FWD:  if (s_host_enabled && tab) wv_nav_action(tab->host_tab_id, WV_NAV_FORWARD); break;
        case HIST_HOME: navigate_active_url(sw_home_url(), strlen(sw_home_url())); break;
        default: break;
        }
    } else if (menu_id == MENU_BOOKMARKS) {
        const SwBookmark *bm = sw_bookmark((size_t)(item - 1));
        if (bm) navigate_active_url(bm->url, strlen(bm->url));
    } else if (menu_id == MENU_WINDOW) {
        select_tab_at((int)(item - 1));
    } else if (s_os_help_menu != NULL && menu_id == s_os_help_menu_id &&
               item == s_os_help_about_item) {
        show_about_dialog();
    } else if (s_menu_help != NULL && menu_id == MENU_HELP && item == HELP_ABOUT) {
        show_about_dialog();
    }
}

/* ---- AppleEvent handlers ---- */

static pascal OSErr ae_core_handler(const AppleEvent *ev, AppleEvent *reply, long refcon)
{
    (void)ev;
    (void)reply;
    if (refcon == 1) {
        s_done = 1;
    }
    return noErr;
}

static pascal OSErr ae_gurl_handler(const AppleEvent *ev, AppleEvent *reply, long refcon)
{
    DescType actual_type = 0;
    Size actual_size = 0;
    char url[WV_MAX_URL_LEN + 1u];
    OSErr err;
    (void)reply;
    (void)refcon;

    err = AEGetParamPtr((AERecord *)ev, keyDirectObject, typeChar, &actual_type,
                        url, (Size)WV_MAX_URL_LEN, &actual_size);
    if (err != noErr) return err;
    if (actual_size <= 0) return paramErr;
    if (actual_size > (Size)WV_MAX_URL_LEN) {
        set_status_override(sw_url_status_text(SW_URL_TOO_LONG), 240u);
        return errAEEventNotHandled;
    }
    url[actual_size] = '\0';

    if (sw_state_tab_count(&s_state) < SW_UI_MAX_TABS) {
        open_new_tab_url_len(url, (size_t)actual_size);
    } else {
        navigate_active_url(url, (size_t)actual_size);
    }
    if (s_win) SelectWindow(s_win);
    return noErr;
}

/* ---- Event handling ---- */

static void handle_content_click(Point local, unsigned short mods, unsigned long when)
{
    ControlHandle hit_ctrl = NULL;
    short ctrl_part;
    SwRect ur;
    int i;
    size_t count = sw_state_tab_count(&s_state);

    /* Native Control Manager push buttons and proportional scrollbar. */
    ctrl_part = FindControl(local, s_win, &hit_ctrl);
    if (ctrl_part != 0 && hit_ctrl != NULL) {
        long ref = GetControlReference(hit_ctrl);
        RGBColor saved_bg;
        if (hit_ctrl == s_vscroll) {
            if (!s_host_enabled || !sw_state_active_const(&s_state)) return;
            s_scroll_prev_val = (int)GetControlValue(s_vscroll);
            s_has_scroll_act_tick = 0;
            sw_apply_theme_bg(s_win_active, &saved_bg);
            ctrl_part = TrackControl(hit_ctrl, local, s_scroll_upp);
            if (ctrl_part == inThumb) {
                /* Handle final thumb delta when running with non-live scrollBarProc fallback. */
                int cur = (int)GetControlValue(s_vscroll);
                int delta = cur - s_scroll_prev_val;
                if (delta != 0) {
                    SwTab *tab = sw_state_active(&s_state);
                    int32_t dy = -(int32_t)delta * SW_SCROLL_THUMB_STEP_PX;
                    if (dy > 1600) dy = 1600;
                    if (dy < -1600) dy = -1600;
                    if (tab && tab->host_tab_id != 0u) {
                        wv_scroll(tab->host_tab_id, s_layout.viewport.w / 2,
                                  s_layout.viewport.h / 2, 0, (int16_t)dy);
                        pump_active_frame();
                    }
                }
            }
            /* Re-center thumb on release for continuous web scrolling. */
            SetControlValue(s_vscroll, SW_SCROLL_BAR_MID);
            s_scroll_prev_val = SW_SCROLL_BAR_MID;
            LabRestoreBackground(&saved_bg);
            return;
        }
        if (hit_ctrl == s_placard || hit_ctrl == s_throbber) {
            return;
        }
        if (hit_ctrl == s_newtab_btn) {
            if (sw_state_tab_count(&s_state) >= SW_UI_MAX_TABS) return;
            sw_apply_theme_bg(s_win_active, &saved_bg);
            ctrl_part = TrackControl(hit_ctrl, local, NULL);
            LabRestoreBackground(&saved_bg);
            if (ctrl_part != 0) open_new_tab_url(sw_home_url());
            return;
        }
        if (ref >= kCtrlRefToolbarBase && ref < kCtrlRefToolbarBase + SW_TBTN_COUNT) {
            int idx = (int)(ref - kCtrlRefToolbarBase);
            if (!toolbar_button_enabled(idx)) return;
            sw_apply_theme_bg(s_win_active, &saved_bg);
            ctrl_part = TrackControl(hit_ctrl, local, NULL);
            LabRestoreBackground(&saved_bg);
            if (ctrl_part != 0) run_toolbar_button(idx);
            return;
        }
    }

    /* URL bar click. */
    sw_url_bar_rect(&s_layout, &ur);
    if (sw_rect_contains(&ur, local.h, local.v)) {
        focus_url_bar(0);
        if (s_url_te) {
            url_setup_font();
            TEClick(local, (mods & shiftKey) ? true : false, s_url_te);
        }
        return;
    }

    /* Tab strip clicks. */
    if (sw_rect_contains(&s_layout.tabstrip, local.h, local.v)) {
        for (i = 0; (size_t)i < count; ++i) {
            SwRect tr, cr;
            sw_tab_rect(&s_layout, count, (size_t)i, &tr, &cr);
            if (sw_rect_contains(&cr, local.h, local.v)) {
                close_tab_at(i);
                return;
            }
            if (sw_rect_contains(&tr, local.h, local.v)) {
                select_tab_at(i);
                return;
            }
        }
        if (count < SW_UI_MAX_TABS) {
            SwRect nr;
            sw_new_tab_rect(&s_layout, count, &nr);
            if (sw_rect_contains(&nr, local.h, local.v)) {
                open_new_tab_url(sw_home_url());
                return;
            }
        }
        return;
    }

    /* Viewport mouse forwarding (down/up/drag/dblclick/right-click). */
    if (sw_rect_contains(&s_layout.viewport, local.h, local.v)) {
        SwTab *tab = sw_state_active(&s_state);
        int hx = 0, hy = 0;
        uint16_t kind = WV_MOUSE_DOWN;
        int is_right = ((mods & ControlKey) != 0 || (mods & optionKey) != 0);
        int dx = local.h - s_last_click_pt.h;
        int dy = local.v - s_last_click_pt.v;

        blur_url_bar();
        if (!s_host_enabled || !tab || tab->host_tab_id == 0u) return;

        if (is_right) {
            kind = WV_MOUSE_RIGHT_CLICK;
        } else if ((when - s_last_click_tick) <= (unsigned long)GetDblTime() &&
                   dx >= -4 && dx <= 4 && dy >= -4 && dy <= 4) {
            kind = WV_MOUSE_DBLCLICK;
        }
        s_last_click_tick = when;
        s_last_click_pt = local;

        map_viewport_to_host(local.h - s_layout.viewport.x,
                             local.v - s_layout.viewport.y, &hx, &hy);
        wv_mouse(tab->host_tab_id, kind, mods, hx, hy);
        if (!is_right) {
            Point prev = local;
            while (StillDown()) {
                Point cur;
                GetMouse(&cur);
                if (cur.h != prev.h || cur.v != prev.v) {
                    map_viewport_to_host(cur.h - s_layout.viewport.x,
                                         cur.v - s_layout.viewport.y, &hx, &hy);
                    wv_mouse(tab->host_tab_id, WV_MOUSE_DRAG, mods, hx, hy);
                    prev = cur;
                }
                pump_active_frame();
            }
            map_viewport_to_host(prev.h - s_layout.viewport.x,
                                 prev.v - s_layout.viewport.y, &hx, &hy);
            wv_mouse(tab->host_tab_id, WV_MOUSE_UP, mods, hx, hy);
        }
    }
}

static void handle_mouse_down(const EventRecord *ev)
{
    WindowPtr hit = NULL;
    short part = FindWindow(ev->where, &hit);

    if (part == inMenuBar) {
        sync_menus_before_open();
        handle_menu_choice(MenuSelect(ev->where));
        return;
    }
    if (hit != s_win) return;

    if (part == inGoAway) {
        if (TrackGoAway(s_win, ev->where)) s_done = 1;
    } else if (part == inDrag) {
        Rect drag_r = qd.screenBits.bounds;
        drag_r.top += SW_MENUBAR_H;
        DragWindow(s_win, ev->where, &drag_r);
    } else if (part == inGrow) {
        Rect limits;
        long sz;
        SetRect(&limits, SW_MIN_WIN_W, SW_MIN_WIN_H,
                (short)(qd.screenBits.bounds.right - 8),
                (short)(qd.screenBits.bounds.bottom - SW_CONTROL_STRIP_H));
        sz = GrowWindow(s_win, ev->where, &limits);
        if (sz != 0) {
            apply_window_resize((int)(sz & 0xFFFF), (int)((sz >> 16) & 0xFFFF));
        }
    } else if (part == inZoomIn || part == inZoomOut) {
        if (TrackBox(s_win, ev->where, part)) {
            int x, y, w, h;
            if (!s_zoomed) {
                Point tl;
                SetPort(s_win);
                tl.h = 0; tl.v = 0;
                LocalToGlobal(&tl);
                s_saved_std_rect.left = tl.h;
                s_saved_std_rect.top = tl.v;
                s_saved_std_rect.right = (short)(tl.h + (s_win->portRect.right - s_win->portRect.left));
                s_saved_std_rect.bottom = (short)(tl.v + (s_win->portRect.bottom - s_win->portRect.top));
                s_has_saved_std = 1;
                x = 4;
                y = SW_MENUBAR_H + SW_TITLEBAR_H + 2;
                w = qd.screenBits.bounds.right - 8;
                h = qd.screenBits.bounds.bottom - y - SW_CONTROL_STRIP_H - 4;
                s_zoomed = 1;
            } else {
                if (s_has_saved_std) {
                    x = s_saved_std_rect.left;
                    y = s_saved_std_rect.top;
                    w = s_saved_std_rect.right - s_saved_std_rect.left;
                    h = s_saved_std_rect.bottom - s_saved_std_rect.top;
                } else {
                    sw_initial_window_rect(qd.screenBits.bounds.right,
                                           qd.screenBits.bounds.bottom,
                                           &x, &y, &w, &h);
                }
                s_zoomed = 0;
            }
            MoveWindow(s_win, (short)x, (short)y, false);
            apply_window_resize(w, h);
        }
    } else if (part == inContent) {
        Point local = ev->where;
        if (FrontWindow() != s_win) {
            SelectWindow(s_win);
            return;
        }
        SetPort(s_win);
        GlobalToLocal(&local);
        handle_content_click(local, ev->modifiers, (unsigned long)ev->when);
    }
}

static void drain_queued_scroll_keys(uint16_t char_code)
{
    int i;
    for (i = 0; i < 16; ++i) {
        EventRecord queued;
        if (!OSEventAvail((INTEGER)(keyDownMask | autoKeyMask), &queued)) break;
        if ((queued.modifiers & cmdKey) != 0) break;
        if ((uint16_t)(queued.message & charCodeMask) != char_code) break;
        if (!GetOSEvent((INTEGER)(keyDownMask | autoKeyMask), &queued)) break;
    }
}

static void handle_key(const EventRecord *ev)
{
    uint16_t char_code = (uint16_t)(ev->message & charCodeMask);
    uint16_t vkey = (uint16_t)((ev->message & keyCodeMask) >> 8);
    uint16_t mods = (uint16_t)ev->modifiers;

    if (mods & cmdKey) {
        if (ev->what == keyDown) {
            if (char_code == '=') {
                SwTab *tab = sw_state_active(&s_state);
                if (s_host_enabled && tab) wv_nav_action(tab->host_tab_id, WV_NAV_ZOOM_IN);
                return;
            }
            sync_menus_before_open();
            handle_menu_choice(MenuKey((short)char_code));
        }
        return;
    }

    if (s_url_focused && s_url_te) {
        if (char_code == 0x0Du || char_code == 0x03u) {
            char raw[WV_MAX_URL_LEN + 1u];
            size_t rlen = read_url_te(raw, sizeof(raw));
            navigate_active_url(raw, rlen);
            return;
        }
        if (char_code == 0x1Bu) {
            sync_url_bar_from_tab();
            blur_url_bar();
            return;
        }
        if (char_code == 0x09u) {
            blur_url_bar();
            return;
        }
        SetPort(s_win);
        url_setup_font();
        if (char_code == 0x7Fu) {
            /* Forward delete. */
            if ((**s_url_te).selStart == (**s_url_te).selEnd &&
                (**s_url_te).selStart < (**s_url_te).teLength) {
                TESetSelect((**s_url_te).selStart, (**s_url_te).selStart + 1, s_url_te);
            }
            TEDelete(s_url_te);
        } else if (char_code == 0x08u || char_code == 0x1Cu || char_code == 0x1Du ||
                   (char_code >= 0x20u && url_te_room() > 0)) {
            TEKey((short)char_code, s_url_te);
        }
        return;
    }

    /* Forward keys to webpage when URL bar is NOT focused. */
    {
        SwTab *tab = sw_state_active(&s_state);
        unsigned long now = (unsigned long)TickCount();
        if (!s_host_enabled || !tab || tab->host_tab_id == 0u) return;

        /* Route navigation scroll keys strictly through WV_OP_SCROLL (never wv_key)
         * so WKWebView does not double-scroll. Coalesce queued wheel momentum bursts. */
        if (char_code == 0x0Bu || char_code == 0x0Cu) {
            drain_queued_scroll_keys(char_code);
            if (ev->what == autoKey && s_has_wheel_tick &&
                char_code == s_last_wheel_char &&
                (now - s_last_wheel_tick) < SW_SCROLL_WHEEL_MIN_TICKS) {
                return;
            }
            s_has_wheel_tick = 1;
            s_last_wheel_tick = now;
            s_last_wheel_char = char_code;
            wv_scroll(tab->host_tab_id, s_layout.viewport.w / 2,
                      s_layout.viewport.h / 2, 0,
                      (char_code == 0x0Bu) ? SW_SCROLL_PAGE_PX : -SW_SCROLL_PAGE_PX);
            return;
        }
        if (char_code == 0x01u || char_code == 0x04u) {
            wv_scroll(tab->host_tab_id, s_layout.viewport.w / 2,
                      s_layout.viewport.h / 2, 0,
                      (char_code == 0x01u) ? 16000 : -16000);
            return;
        }

        /* WaitNextEvent masks keyUp, so pair every forwarded key with WV_KEY_UP. */
        {
            uint16_t kind = (ev->what == autoKey) ? WV_KEY_AUTO : WV_KEY_DOWN;
            wv_key(tab->host_tab_id, kind, mods, vkey, char_code);
            wv_key(tab->host_tab_id, WV_KEY_UP, mods, vkey, char_code);
        }
    }
}

static void handle_idle(void)
{
    unsigned long now = (unsigned long)TickCount();
    int collapsed = window_is_collapsed();
    int vis = (s_win_active && !collapsed) ? 1 : 0;
    SwTab *tab = sw_state_active(&s_state);

    if (s_url_focused && s_url_te && s_win_active) {
        SetPort(s_win);
        url_setup_font();
        TEIdle(s_url_te);
    }

    if (tab && tab->host_tab_id != 0u && s_last_visible_sent != vis) {
        s_last_visible_sent = vis;
        wv_set_visible(tab->host_tab_id, vis);
    }

    if (s_win_active && !collapsed && s_win) {
        Point local;
        SetPort(s_win);
        GetMouse(&local);
        apply_cursor_for_point(local);
        /* Throttle hover events to <= 12 Hz (5 ticks @ 60 Hz). */
        if (s_host_enabled && tab && tab->host_tab_id != 0u &&
            sw_rect_contains(&s_layout.viewport, local.h, local.v) &&
            (now - s_last_hover_tick) >= 5u) {
            int hx = 0, hy = 0;
            s_last_hover_tick = now;
            map_viewport_to_host(local.h - s_layout.viewport.x,
                                 local.v - s_layout.viewport.y, &hx, &hy);
            wv_mouse(tab->host_tab_id, WV_MOUSE_MOVE, 0u, hx, hy);
        }
    }

    if (s_host_enabled && !collapsed) {
        unsigned long state_period = s_win_active ? 12u : 30u;
        unsigned long frame_period = s_win_active ? 2u : 10u;
        if ((now - s_last_state_tick) >= state_period) {
            s_last_state_tick = now;
            poll_active_state();
        }
        if ((now - s_last_frame_tick) >= frame_period) {
            s_last_frame_tick = now;
            pump_active_frame();
        }
    }

    if (s_throbber && s_throbber_vis && s_win_active && !collapsed &&
        (now - s_last_throb_tick) >= 6u) {
        RGBColor saved_bg;
        s_last_throb_tick = now;
        SetPort(s_win);
        sw_apply_theme_bg(s_win_active, &saved_bg);
        Draw1Control(s_throbber);
        LabRestoreBackground(&saved_bg);
    }

    if (active_override() == NULL && s_status_override_until != 0u) {
        s_status_override_until = 0u;
        inval_chrome();
    }
}

/* ---- Entry point ---- */

int main(void)
{
    int wx, wy, ww, wh;
    Rect wr;
    EventRecord ev;

    InitGraf(&qd.thePort);
    InitFonts();
    InitWindows();
    InitMenus();
    TEInit();
    InitDialogs(NULL);
    InitCursor();

    s_registered = (RegisterAppearanceClient() == 0);
    setup_menus();
    sw_state_init(&s_state);

    /* Prepare persistent MixedMode 68k trap descriptor for 0xfe67. */
    MakeDataExecutable(kWebViewTrapStub, sizeof(kWebViewTrapStub));
    s_trap_upp = NewRoutineDescriptor((ProcPtr)kWebViewTrapStub,
                                      kWebViewTrapProcInfo, kM68kISA);

    sw_initial_window_rect(qd.screenBits.bounds.right, qd.screenBits.bounds.bottom,
                           &wx, &wy, &ww, &wh);
    SetRect(&wr, (short)wx, (short)wy, (short)(wx + ww), (short)(wy + wh));
    s_win = NewCWindow(NULL, &wr, (ConstStr255Param)"\010SheepWeb",
                       false, kZoomDocProc, (WindowPtr)-1L, true, 0);
    if (!s_win) goto cleanup;

    /* Set theme background once at creation (never with doErase=true inside updates). */
    sw_sync_window_theme_bg();
    sw_compute_layout(ww, wh, &s_layout);
    ensure_viewport_gworld(s_layout.viewport.w, s_layout.viewport.h);
    create_url_te();
    create_controls();

    /* Install AppleEvent handlers (core + 'GURL'). */
    s_ae_core_upp = NewAEEventHandlerUPP(ae_core_handler);
    if (s_ae_core_upp) {
        AEInstallEventHandler(kCoreEventClass, kAEOpenApplication, s_ae_core_upp, 0, false);
        AEInstallEventHandler(kCoreEventClass, kAEQuitApplication, s_ae_core_upp, 1, false);
    }
    s_ae_gurl_upp = NewAEEventHandlerUPP(ae_gurl_handler);
    if (s_ae_gurl_upp) {
        AEInstallEventHandler(kAEClassGURL, kAEEventGURL, s_ae_gurl_upp, 0, false);
    }

    (void)wv_hello();
    open_new_tab_url(sw_home_url());

    ShowWindow(s_win);
    SelectWindow(s_win);
    s_win_active = 1;
    sync_controls();

    while (!s_done) {
        unsigned long sleep_ticks = (s_host_enabled && s_win_active && !window_is_collapsed()) ? 2u : 10u;
        handle_idle();
        if (!WaitNextEvent(everyEvent, &ev, sleep_ticks, NULL)) continue;
        switch (ev.what) {
        case updateEvt:
            if ((WindowPtr)ev.message == s_win) {
                BeginUpdate(s_win);
                draw_window();
                EndUpdate(s_win);
            }
            break;
        case activateEvt:
            if ((WindowPtr)ev.message == s_win) {
                s_win_active = !!(ev.modifiers & activeFlag);
                sw_sync_window_theme_bg();
                if (s_url_te && s_url_focused) {
                    SetPort(s_win);
                    url_setup_font();
                    if (s_win_active) TEActivate(s_url_te);
                    else TEDeactivate(s_url_te);
                }
                sync_controls();
                inval_chrome();
            }
            break;
        case osEvt:
            if (((ev.message >> 24) & 0xFFu) == kSuspendResumeMsg) {
                s_win_active = !!(ev.message & kResumeFlag);
                sw_sync_window_theme_bg();
                if (s_url_te && s_url_focused) {
                    SetPort(s_win);
                    url_setup_font();
                    if (s_win_active) TEActivate(s_url_te);
                    else TEDeactivate(s_url_te);
                }
                sync_controls();
                inval_chrome();
            }
            break;
        case kHighLevelEvent:
            AEProcessAppleEvent(&ev);
            break;
        case mouseDown:
            handle_mouse_down(&ev);
            break;
        case keyDown:
        case autoKey:
            handle_key(&ev);
            break;
        default:
            break;
        }
    }

cleanup:
    if (s_host_enabled) {
        size_t i;
        for (i = 0; i < SW_UI_MAX_TABS; ++i) {
            if (s_state.tabs[i].occupied && s_state.tabs[i].host_tab_id != 0u) {
                wv_close_tab(s_state.tabs[i].host_tab_id);
            }
        }
    }
    if (s_ae_gurl_upp) {
        AERemoveEventHandler(kAEClassGURL, kAEEventGURL, s_ae_gurl_upp, false);
        DisposeAEEventHandlerUPP(s_ae_gurl_upp);
    }
    if (s_ae_core_upp) {
        AERemoveEventHandler(kCoreEventClass, kAEOpenApplication, s_ae_core_upp, false);
        AERemoveEventHandler(kCoreEventClass, kAEQuitApplication, s_ae_core_upp, false);
        DisposeAEEventHandlerUPP(s_ae_core_upp);
    }
    if (s_scroll_upp) {
        DisposeControlActionUPP(s_scroll_upp);
        s_scroll_upp = NULL;
    }
    if (s_trap_upp) DisposeRoutineDescriptor(s_trap_upp);
    dispose_url_te();
    dispose_viewport_gworld();
    if (s_os_help_menu != NULL && s_os_help_added_count > 0 && s_os_help_first_added > 0) {
        short k;
        for (k = (short)(s_os_help_added_count - 1); k >= 0; --k) {
            short item = (short)(s_os_help_first_added + k);
            if (CountMItems(s_os_help_menu) >= item) {
                DeleteMenuItem(s_os_help_menu, item);
            }
        }
        s_os_help_menu = NULL;
        s_os_help_menu_id = 0;
        s_os_help_first_added = 0;
        s_os_help_about_item = 0;
        s_os_help_added_count = 0;
    }
    if (s_win) DisposeWindow(s_win);
    if (s_registered) UnregisterAppearanceClient();
    return 0;
}
