#ifndef SHEEPPHOTO_HUESAT_H
#define SHEEPPHOTO_HUESAT_H

#include "sp_state.h"

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Custom Classic Mac OS 9 QuickDraw Hue/Saturation dialog for SheepPhoto.
 *
 * Pure-C11 per-range adjustment model (Master + 6 hue bands matching
 * engine/src/adjust.rs), zero-libm HSL->RGB spectrum ramp evaluation,
 * Colorize mode semantics, and exact JSON encoding (zero %f/%g/%llu).
 * Movable-modal UI fits cleanly inside 640x480 (340 x 308 <= 380 px).
 */

#define SP_HUESAT_DLG_W        340
#define SP_HUESAT_DLG_H        308
#define SP_HUESAT_CHANNEL_COUNT 7  /* 0=Master, 1=Reds, 2=Yellows, 3=Greens, 4=Cyans, 5=Blues, 6=Magentas */

typedef struct {
    int hue;        /* -180..+180 */
    int saturation; /* -100..+100 */
    int lightness;  /* -100..+100 */
} SpHueSatRange;

typedef struct {
    SpHueSatRange ranges[SP_HUESAT_CHANNEL_COUNT];
    int           active_channel;  /* 0..6 */
    int           colorize;        /* 0 or 1 */
    int           preview_enabled; /* 0 or 1 */
} SpHueSatModel;

void sp_huesat_init(SpHueSatModel *m);
void sp_huesat_reset_channel(SpHueSatModel *m, int ch);
void sp_huesat_reset_all(SpHueSatModel *m);
void sp_huesat_clamp_range(SpHueSatRange *r);
int  sp_huesat_range_is_default(const SpHueSatRange *r);
void sp_huesat_set_colorize(SpHueSatModel *m, int enabled);
const char *sp_huesat_channel_label(int ch);
const char *sp_huesat_channel_key(int ch);

/* Pure-C11 zero-libm HSL->RGB helper (h_deg wrapped to 0..360, s/l clamped 0..1). */
void sp_huesat_hsl_to_rgb(float h_deg, float s, float l, uint8_t rgb[3]);

/* Dual rainbow spectrum ramp evaluator (is_output=0 for reference, 1 for live adjusted). */
void sp_huesat_eval_ramp_rgb(const SpHueSatModel *m, int is_output,
                             int pos, int width, uint8_t rgb[3]);

/* Exact JSON encoding matching apps/SheepPhoto/engine/src/adjust.rs (zero %f/%llu). */
int  sp_huesat_encode_params_json(const SpHueSatModel *m, char *out, size_t cap);
int  sp_huesat_encode_exec_json(const SpHueSatModel *m, char *out, size_t cap);
int  sp_huesat_encode_preview_json(const SpHueSatModel *m, char *out, size_t cap);

#if !defined(SP_HOST_TEST)
#include <Multiverse.h>

typedef struct {
    void *user;
    void (*on_preview_set)(void *user, const char *preview_json, uint32_t json_len);
    void (*on_preview_clear)(void *user);
    unsigned (*on_cooperative_idle)(void *user);
    void (*on_update)(void *user, WindowPtr win);
} SpHueSatCallbacks;

/* Runs native movableDBoxProc Hue/Saturation dialog. Returns 1 on OK, 0 on Cancel. */
int  sp_huesat_run_modal(SpHueSatModel *m, SpAppState *st,
                         const SpHueSatCallbacks *cb);
#endif

#ifdef __cplusplus
}
#endif

#endif /* SHEEPPHOTO_HUESAT_H */
