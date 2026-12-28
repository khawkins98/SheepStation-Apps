#ifndef SHEEPPHOTO_STUDIOS_UI_H
#define SHEEPPHOTO_STUDIOS_UI_H

#include "sp_studios.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Classic Mac OS 9 Appearance Manager modal UIs for the M9 studios:
 *   1. New Document (File > New...)
 *   2. Image Size (Image > Image Size...)
 *   3. Export / Save for Web (File > Export...)
 *   4. Fill (Edit > Fill...) & Stroke (Edit > Stroke...)
 *   5. Layer Styles / Blending Options (Layer > Layer Styles..., SHUI_DLG_SIDEBAR)
 *   6. Liquify Studio (Filter > Liquify..., SHUI_DLG_STUDIO)
 *
 * Popup menu ID allocation (strictly disjoint from 900..931, 940..989):
 *   932 New Doc Preset          939 Stroke Position
 *   933 New Doc Unit            990 Layer Styles Stroke Position
 *   934 New Doc DPI             991 Layer Styles Glow Source
 *   935 New Doc Background      992 Layer Styles Bevel Style
 *   936 Image Size Resample     993 Layer Styles Bevel Technique
 *   937 Export Format           994 Layer Styles Gradient Style
 *   938 Fill Source             995..999 reserved (unused)
 *
 * Every dialog strictly satisfies height <= 380 px for 640x480 screens,
 * uses SHUI_DLG_MODAL_CLASS (4u), keeps large structs static, deletes every
 * popup menu on exit, and drains updateMask after DisposeWindow.
 */

#define SP_STUDIOS_POPUP_NEWDOC_PRESET   932
#define SP_STUDIOS_POPUP_NEWDOC_UNIT     933
#define SP_STUDIOS_POPUP_NEWDOC_DPI      934
#define SP_STUDIOS_POPUP_NEWDOC_BG       935
#define SP_STUDIOS_POPUP_IMGSIZE_RS      936
#define SP_STUDIOS_POPUP_EXPORT_FMT      937
#define SP_STUDIOS_POPUP_FILL_SRC        938
#define SP_STUDIOS_POPUP_STROKE_POS      939
#define SP_STUDIOS_POPUP_FX_STROKE_POS   990
#define SP_STUDIOS_POPUP_FX_GLOW_SRC     991
#define SP_STUDIOS_POPUP_FX_BEVEL_STYLE  992
#define SP_STUDIOS_POPUP_FX_BEVEL_TECH   993
#define SP_STUDIOS_POPUP_FX_GRAD_STYLE   994

#if !defined(SP_HOST_TEST)
#include <Multiverse.h>

typedef struct {
    void *user;
    void (*on_update)(void *user, WindowPtr win);
    unsigned (*on_cooperative_idle)(void *user);
    int (*pick_color)(void *user, const char *prompt, uint8_t io_rgba[4]);
    /* Synchronous-cooperative OP_EXEC sender for Layer Styles preview & Liquify.
       Returns 1 if accepted/submitted, 0 on error. */
    int (*on_exec)(void *user, const char *json, uint32_t len, const char *msg);
    /* Wait cooperatively for any active engine op to finish. Returns 1 on ok, 0 on err/timeout. */
    int (*on_wait_idle)(void *user, unsigned timeout_ticks);
    /* Undo one preview edit cooperatively (returns 1 on ok, 0 on err/timeout). */
    int (*on_undo)(void *user);
    /* Request a fresh doc thumbnail (<= 64x64) during Liquify and copy into dst_gw.
       Returns 1 on success with *io_w and *io_h filled, 0 otherwise. */
    int (*on_fetch_thumb)(void *user, GWorldPtr *io_gw, int *io_w, int *io_h);
} SpStudiosCallbacks;

int sp_studios_ui_new_doc_mac(SpNewDocModel *m, SpAppState *st,
                              const SpStudiosCallbacks *cb);
int sp_studios_ui_image_size_mac(SpImageSizeModel *m, SpAppState *st,
                                 const SpStudiosCallbacks *cb);
int sp_studios_ui_export_mac(SpExportModel *m, SpAppState *st,
                             const SpStudiosCallbacks *cb);
int sp_studios_ui_fill_mac(SpFillStrokeModel *m, SpAppState *st,
                           const SpStudiosCallbacks *cb);
int sp_studios_ui_stroke_mac(SpFillStrokeModel *m, SpAppState *st,
                             const SpStudiosCallbacks *cb);
int sp_studios_ui_layer_styles_mac(SpLayerEffectsModel *m, uint64_t layer_id,
                                   SpAppState *st, const SpStudiosCallbacks *cb);
int sp_studios_ui_liquify_mac(SpLiquifyModel *m, uint64_t layer_id,
                              GWorldPtr initial_gw, int init_w, int init_h,
                              SpAppState *st, const SpStudiosCallbacks *cb);
#endif /* !SP_HOST_TEST */

#ifdef __cplusplus
}
#endif

#endif /* SHEEPPHOTO_STUDIOS_UI_H */
