#ifndef SHEEPPHOTO_CURVES_H
#define SHEEPPHOTO_CURVES_H

#include "sp_levels.h"
#include "sp_state.h"

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Custom Classic Mac OS 9 QuickDraw Curves dialog for SheepPhoto.
 *
 * Pure-C11 monotone Hermite cubic spline (Fritsch-Carlson) evaluation,
 * interactive control-point manipulation (max 16 pts/channel, locked
 * endpoint x=0 / x=255, strictly increasing x), and exact JSON encoding
 * matching engine/src/adjust.rs (zero %f/%llu in snprintf).
 * Movable-modal UI uses a crisp 192x192 grid (290 x 304 <= 380 px on 640x480).
 */

#define SP_CURVES_MAX_POINTS  16u
#define SP_CURVES_GRID_PX     192

typedef struct {
    int x; /* 0..255 */
    int y; /* 0..255 */
} SpCurvePoint;

typedef struct {
    uint32_t     count;
    SpCurvePoint pts[SP_CURVES_MAX_POINTS];
} SpCurvesChannel;

typedef struct {
    SpCurvesChannel   ch[4];          /* 0=RGB (master), 1=Red, 2=Green, 3=Blue */
    int               active_channel; /* 0..3 */
    int               selected_pt;
    int               preview_enabled;
    SpLevelsHistogram hist;
} SpCurvesModel;

void sp_curves_init(SpCurvesModel *m);
void sp_curves_reset_channel(SpCurvesModel *m, int ch);
void sp_curves_reset_all(SpCurvesModel *m);
int  sp_curves_channel_is_identity(const SpCurvesChannel *c);

/* Control-point editing (strictly increasing x, endpoints pinned to x=0 and x=255). */
int  sp_curves_add_point(SpCurvesChannel *c, int x, int y);
int  sp_curves_move_point(SpCurvesChannel *c, int idx, int new_x, int new_y);
int  sp_curves_delete_point(SpCurvesChannel *c, int idx);
int  sp_curves_hit_point(const SpCurvesChannel *c, int grid_x, int grid_y,
                         int grid_size, int px, int py, int tol);

/* Fritsch-Carlson monotone Hermite cubic spline evaluator (clamped 0..255). */
int  sp_curves_eval(const SpCurvesChannel *c, int x);
void sp_curves_build_lut(const SpCurvesChannel *c, uint8_t lut[256]);

/* Exact JSON encoding matching apps/SheepPhoto/engine/src/adjust.rs (zero %f/%llu). */
int  sp_curves_encode_params_json(const SpCurvesModel *m, char *out, size_t cap);
int  sp_curves_encode_exec_json(const SpCurvesModel *m, char *out, size_t cap);
int  sp_curves_encode_preview_json(const SpCurvesModel *m, char *out, size_t cap);

#if !defined(SP_HOST_TEST)
#include <Multiverse.h>

typedef struct {
    void *user;
    void (*on_request_histogram)(void *user);
    void (*on_preview_set)(void *user, const char *preview_json, uint32_t json_len);
    void (*on_preview_clear)(void *user);
    unsigned (*on_cooperative_idle)(void *user);
    void (*on_update)(void *user, WindowPtr win);
} SpCurvesCallbacks;

void sp_curves_supply_histogram_mac(const SpLevelsHistogram *h);
int  sp_curves_run_modal(SpCurvesModel *m, SpAppState *st,
                         const SpCurvesCallbacks *cb);
#endif

#ifdef __cplusplus
}
#endif

#endif /* SHEEPPHOTO_CURVES_H */
