#ifndef SHEEPPHOTO_COLOR_UI_H
#define SHEEPPHOTO_COLOR_UI_H

#include "sp_state.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Classic Mac OS 9 Color & Swatches floating palette:
 *   - Live RGB or HSB sliders (kControlSliderProc + kControlSliderLiveFeedback = 50)
 *     with numeric readouts and mode toggle button.
 *   - Overlapping FG/BG preview swatches (click opens ColorPickerLib GetColor)
 *     plus #RRGGBB hex label.
 *   - Clickable 6x8 curated Photoshop-style Swatches grid (48 colors;
 *     click sets FG, Option-click sets BG).
 *   - Bidirectional sync with Tools palette swatches & Eyedropper.
 */

#define SP_COLOR_PALETTE_W     196
#define SP_COLOR_PALETTE_H     214
#define SP_COLOR_SWATCH_COLS   8
#define SP_COLOR_SWATCH_ROWS   6
#define SP_COLOR_SWATCH_COUNT  (SP_COLOR_SWATCH_COLS * SP_COLOR_SWATCH_ROWS)

/* Pure-C11 color math & hit testing (safe for host unit tests). */
void sp_color_rgb_to_hsb(uint8_t r, uint8_t g, uint8_t b,
                         int *out_h, int *out_s, int *out_b);
void sp_color_hsb_to_rgb(int h, int s, int b,
                         uint8_t *out_r, uint8_t *out_g, uint8_t *out_b);
void sp_color_fmt_hex(const uint8_t rgba[4], char out[8]);
int  sp_color_swatch_count(void);
int  sp_color_swatch_get(int idx, uint8_t out_rgb[3]);
int  sp_color_swatch_hit(int lx, int ly, int *out_idx);
int  sp_color_hit_fg_swatch(int lx, int ly);
int  sp_color_hit_bg_swatch(int lx, int ly);

#if !defined(SP_HOST_TEST)
#include <Multiverse.h>

typedef void (*SpColorChangedFn)(void *user);

int       sp_color_ui_create_mac(const SpLayout *layout);
void      sp_color_ui_dispose_mac(void);
void      sp_color_ui_show_mac(int visible);
WindowPtr sp_color_ui_win(void);
void      sp_color_ui_sync_mac(const SpAppState *st);
void      sp_color_ui_refresh_mac(const SpAppState *st);
void      sp_color_ui_paint_mac(const SpAppState *st);
void      sp_color_ui_click_mac(SpAppState *st, Point local, unsigned modifiers,
                                SpColorChangedFn on_changed, void *user);
#endif

#ifdef __cplusplus
}
#endif

#endif /* SHEEPPHOTO_COLOR_UI_H */
