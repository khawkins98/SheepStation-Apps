#ifndef SHEEPPHOTO_COLORBAL_H
#define SHEEPPHOTO_COLORBAL_H

#include "sp_state.h"

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Custom Classic Mac OS 9 QuickDraw Color Balance dialog for SheepPhoto.
 *
 * Pure-C11 3-range tone balance model (Shadows / Midtones / Highlights,
 * each holding Cyan-Red, Magenta-Green, Yellow-Blue in -100..+100) and
 * exact JSON encoding matching engine/src/adjust.rs (zero %f/%g/%llu).
 * Movable-modal UI fits cleanly inside 640x480 (360 x 268 <= 380 px).
 */

#define SP_COLORBAL_DLG_W      360
#define SP_COLORBAL_DLG_H      268
#define SP_COLORBAL_TONE_COUNT 3 /* 0=Shadows, 1=Midtones, 2=Highlights */

enum {
    SP_COLORBAL_SHADOWS    = 0,
    SP_COLORBAL_MIDTONES   = 1,
    SP_COLORBAL_HIGHLIGHTS = 2
};

typedef struct {
    int tones[SP_COLORBAL_TONE_COUNT][3]; /* [tone][0=C/R, 1=M/G, 2=Y/B], -100..+100 */
    int active_tone;                      /* 0=Shadows, 1=Midtones (default), 2=Highlights */
    int preserve_luminosity;              /* default 1 (matching adjust.rs) */
    int preview_enabled;                  /* 0 or 1 */
} SpColorBalModel;

void sp_colorbal_init(SpColorBalModel *m);
void sp_colorbal_reset_tone(SpColorBalModel *m, int tone);
void sp_colorbal_reset_all(SpColorBalModel *m);
void sp_colorbal_clamp_tone(int vals[3]);
const char *sp_colorbal_tone_key(int tone);
const char *sp_colorbal_tone_label(int tone);

/* Exact JSON encoding matching apps/SheepPhoto/engine/src/adjust.rs (zero %f/%llu). */
int  sp_colorbal_encode_params_json(const SpColorBalModel *m, char *out, size_t cap);
int  sp_colorbal_encode_exec_json(const SpColorBalModel *m, char *out, size_t cap);
int  sp_colorbal_encode_preview_json(const SpColorBalModel *m, char *out, size_t cap);

#if !defined(SP_HOST_TEST)
#include <Multiverse.h>

typedef struct {
    void *user;
    void (*on_preview_set)(void *user, const char *preview_json, uint32_t json_len);
    void (*on_preview_clear)(void *user);
    unsigned (*on_cooperative_idle)(void *user);
    void (*on_update)(void *user, WindowPtr win);
} SpColorBalCallbacks;

/* Runs native movableDBoxProc Color Balance dialog. Returns 1 on OK, 0 on Cancel. */
int  sp_colorbal_run_modal(SpColorBalModel *m, SpAppState *st,
                           const SpColorBalCallbacks *cb);
#endif

#ifdef __cplusplus
}
#endif

#endif /* SHEEPPHOTO_COLORBAL_H */
