#ifndef SHEEPPHOTO_LEVELS_H
#define SHEEPPHOTO_LEVELS_H

#include "sp_state.h"

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Custom Classic Mac OS 9 QuickDraw Levels dialog for SheepPhoto.
 *
 * Pure-C11 histogram parser (matching engine.rs document.histogram),
 * 0.5%-clipped Auto Levels math, strict channel clamping, and exact JSON
 * encoding (matching engine/src/adjust.rs, zero %f/%llu in snprintf).
 * Movable-modal UI fits cleanly inside 640x480 (340 x 356 <= 380 px).
 */

typedef struct {
    int   in_black;   /* 0..253, strictly < in_white */
    int   in_white;   /* 2..255, strictly > in_black */
    float gamma;      /* 0.10..9.99 */
    int   out_black;  /* 0..255 */
    int   out_white;  /* 0..255 */
} SpLevelsChannel;

typedef struct {
    uint64_t r[256];
    uint64_t g[256];
    uint64_t b[256];
    uint64_t luma[256];
    uint64_t samples;
    int      valid;
} SpLevelsHistogram;

typedef struct {
    SpLevelsChannel   ch[4];          /* 0=RGB (master), 1=Red, 2=Green, 3=Blue */
    int               active_channel; /* 0..3 */
    int               preview_enabled;
    SpLevelsHistogram hist;
} SpLevelsModel;

void sp_levels_init(SpLevelsModel *m);
void sp_levels_reset_channel(SpLevelsModel *m, int ch);
void sp_levels_reset_all(SpLevelsModel *m);
void sp_levels_clamp_channel(SpLevelsChannel *c);
int  sp_levels_channel_is_default(const SpLevelsChannel *c);

/* Parse JSON reply from engine document.histogram (zero heap). */
int  sp_levels_parse_histogram(const char *json, size_t len, SpLevelsHistogram *out);

/* 0.5%-clipped Auto Levels calculation from a single 256-bin histogram channel. */
void sp_levels_auto_channel(const uint64_t bins[256], uint64_t total_samples,
                            SpLevelsChannel *out);
void sp_levels_auto(SpLevelsModel *m);

/* Exact JSON encoding matching apps/SheepPhoto/engine/src/adjust.rs (zero %f/%llu). */
int  sp_levels_encode_params_json(const SpLevelsModel *m, char *out, size_t cap);
int  sp_levels_encode_exec_json(const SpLevelsModel *m, char *out, size_t cap);
int  sp_levels_encode_preview_json(const SpLevelsModel *m, char *out, size_t cap);

#if !defined(SP_HOST_TEST)
#include <Multiverse.h>

typedef struct {
    void *user;
    void (*on_request_histogram)(void *user);
    void (*on_preview_set)(void *user, const char *preview_json, uint32_t json_len);
    void (*on_preview_clear)(void *user);
    unsigned (*on_cooperative_idle)(void *user);
    void (*on_update)(void *user, WindowPtr win);
} SpLevelsCallbacks;

/* Feed parsed histogram from engine reply into the active open Levels/Curves dialog. */
void sp_levels_supply_histogram_mac(const SpLevelsHistogram *h);

/* Runs native movableDBoxProc Levels dialog. Returns 1 on OK, 0 on Cancel. */
int  sp_levels_run_modal(SpLevelsModel *m, SpAppState *st,
                         const SpLevelsCallbacks *cb);
#endif

#ifdef __cplusplus
}
#endif

#endif /* SHEEPPHOTO_LEVELS_H */
