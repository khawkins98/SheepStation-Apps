#ifndef SHEEPPHOTO_INFO_UI_H
#define SHEEPPHOTO_INFO_UI_H

#include "sp_state.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Classic Mac OS 9 Navigator & Info floating palette:
 *   - Live Zoom slider (25%..800%, kControlSliderLiveFeedback = 50)
 *     plus [100%] and [Fit] buttons.
 *   - Live cursor X / Y doc coords, sampled R / G / B / A readout + swatch,
 *     active selection W x H, and document dimensions + color mode.
 */

#define SP_INFO_PALETTE_W  196
#define SP_INFO_PALETTE_H  168

/* Pure-C11 zoom slider math & readout formatters (safe for host unit tests). */
int  sp_info_slider_to_zoom(int pos);
int  sp_info_zoom_to_slider(int zoom_pct);
void sp_info_format_cursor(const SpAppState *st, char *out, size_t cap);
void sp_info_format_rgba(const SpAppState *st, char *out, size_t cap);
void sp_info_format_sel(const SpAppState *st, char *out, size_t cap);
void sp_info_format_doc(const SpAppState *st, char *out, size_t cap);

#if !defined(SP_HOST_TEST)
#include <Multiverse.h>
#include "sp_levels.h"

typedef void (*SpInfoCmdFn)(void *user, int cmd_id);
typedef void (*SpInfoZoomFn)(void *user, int zoom_pct);
typedef void (*SpInfoPanFn)(void *user, int pan_x, int pan_y);

int       sp_info_ui_create_mac(const SpLayout *layout);
void      sp_info_ui_dispose_mac(void);
void      sp_info_ui_show_mac(int visible);
WindowPtr sp_info_ui_win(void);
void      sp_info_ui_set_minimap_mac(GWorldPtr gw, int w, int h, uint32_t doc_rev);
void      sp_info_ui_set_histogram_mac(const SpLevelsHistogram *hist);
void      sp_info_ui_set_pan_cb_mac(SpInfoPanFn on_pan, void *user);
void      sp_info_ui_sync_mac(const SpAppState *st);
void      sp_info_ui_refresh_mac(const SpAppState *st);
void      sp_info_ui_paint_mac(const SpAppState *st);
void      sp_info_ui_click_mac(SpAppState *st, Point local,
                               SpInfoCmdFn on_cmd, SpInfoZoomFn on_zoom,
                               void *user);
#endif

#ifdef __cplusplus
}
#endif

#endif /* SHEEPPHOTO_INFO_UI_H */
