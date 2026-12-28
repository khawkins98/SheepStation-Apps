#ifndef SHEEPWEB_SW_STATE_H
#define SHEEPWEB_SW_STATE_H

#include "sw_abi.h"
#include "sw_wire.h"

#ifdef __cplusplus
extern "C" {
#endif

#define SW_UI_MAX_TABS        4u
#define SW_BOOKMARK_COUNT     5u

#define SW_MENUBAR_H          20
#define SW_TITLEBAR_H         20
#define SW_CONTROL_STRIP_H    32
#define SW_TOOLBAR_H          34
#define SW_TABSTRIP_H         22
#define SW_SCROLLBAR_W        16
#define SW_STATUSBAR_H        18
#define SW_MIN_WIN_W          320
#define SW_MIN_WIN_H          220
#define SW_MAX_VIEWPORT_BYTES 6291456u /* 6 MiB */

typedef struct SwRect {
    int x;
    int y;
    int w;
    int h;
} SwRect;

typedef struct SwLayout {
    int    win_w;
    int    win_h;
    SwRect toolbar;
    SwRect tabstrip;
    SwRect viewport;
    SwRect scrollbar;
    SwRect statusbar;
    SwRect growbox;
} SwLayout;

enum {
    SW_TBTN_BACK   = 0,
    SW_TBTN_FWD    = 1,
    SW_TBTN_RELOAD = 2,
    SW_TBTN_HOME   = 3,
    SW_TBTN_MUTE   = 4,
    SW_TBTN_COUNT  = 5
};

enum {
    SW_SBTN_UP     = 0,
    SW_SBTN_PGUP   = 1,
    SW_SBTN_PGDN   = 2,
    SW_SBTN_DOWN   = 3,
    SW_SBTN_COUNT  = 4
};

typedef struct SwBookmark {
    const char *title;
    const char *url;
} SwBookmark;

typedef struct SwTab {
    uint8_t  occupied;
    uint16_t host_tab_id;
    char     url[WV_MAX_URL_LEN + 1u];
    char     title[256];
    char     hover[512];
    uint8_t  loading;
    uint8_t  progress;
    uint8_t  can_back;
    uint8_t  can_fwd;
    uint8_t  muted;
    uint8_t  frame_ready;
    uint8_t  cursor;
    uint32_t frame_seq;
    uint32_t src_w;
    uint32_t src_h;
} SwTab;

typedef struct SwBrowserState {
    SwTab tabs[SW_UI_MAX_TABS];
    int   active_idx;
} SwBrowserState;

const SwBookmark *sw_bookmark(size_t idx);
const char *sw_home_url(void);

void sw_initial_window_rect(int screen_w, int screen_h,
                            int *out_x, int *out_y, int *out_w, int *out_h);
void sw_compute_layout(int win_w, int win_h, SwLayout *out);
void sw_clamp_viewport_dims(int req_w, int req_h, int *out_w, int *out_h);

void sw_toolbar_button_rect(const SwLayout *l, int btn_idx, SwRect *out);
void sw_url_bar_rect(const SwLayout *l, SwRect *out);
void sw_scroll_button_rect(const SwLayout *l, int btn_idx, SwRect *out);
void sw_tab_rect(const SwLayout *l, size_t count, size_t idx,
                 SwRect *out_tab, SwRect *out_close);
void sw_new_tab_rect(const SwLayout *l, size_t count, SwRect *out);
int  sw_rect_contains(const SwRect *r, int x, int y);

void sw_state_init(SwBrowserState *st);
size_t sw_state_tab_count(const SwBrowserState *st);
int  sw_state_add_tab(SwBrowserState *st, uint16_t host_tab_id, const char *url);
int  sw_state_close_tab(SwBrowserState *st, int idx);
int  sw_state_select_tab(SwBrowserState *st, int idx);
int  sw_state_find_by_host_id(const SwBrowserState *st, uint16_t host_tab_id);
SwTab *sw_state_active(SwBrowserState *st);
const SwTab *sw_state_active_const(const SwBrowserState *st);
void sw_state_apply_json(SwTab *tab, const SwTabStateJson *js);
void sw_state_apply_flags(SwTab *tab, uint32_t flags);

/* Pure-integer formatting (no %f/%zu/%lld for Retro68 snprintf safety). */
void sw_tab_label(const SwTab *tab, char *out, size_t out_cap);
void sw_window_title(const SwTab *tab, char *out, size_t out_cap);
void sw_format_status(const SwBrowserState *st, int host_enabled,
                      const char *override_msg, char *out, size_t out_cap);

#ifdef __cplusplus
}
#endif

#endif /* SHEEPWEB_SW_STATE_H */
