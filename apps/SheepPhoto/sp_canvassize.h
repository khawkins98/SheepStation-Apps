#ifndef SHEEPPHOTO_CANVASSIZE_H
#define SHEEPPHOTO_CANVASSIZE_H

#include "sp_state.h"

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Custom Classic Mac OS 9 QuickDraw Canvas Size dialog for SheepPhoto.
 *
 * Pure-C11 dimension clamping (1..8192), Relative delta mode, clickable
 * 3x3 anchor grid hit-testing, anchor offset calculation matching
 * engine/src/engine.rs exec_document_canvas_size verbatim, and exact JSON
 * encoding (zero %f/%g/%llu).
 *
 * Note on Canvas Extension Color: engine.rs exec_document_canvas_size
 * currently accepts only {w, h, anchor} and always extends transparently.
 * The popup displays the classic 5 options with non-Transparent items
 * unavailable/dimmed and does NOT emit an undocumented JSON key.
 *
 * Movable-modal UI fits cleanly inside 640x480 (340 x 308 <= 380 px).
 */

#define SP_CANVASSIZE_DLG_W  340
#define SP_CANVASSIZE_DLG_H  308
#define SP_CANVASSIZE_MIN    1
#define SP_CANVASSIZE_MAX    8192

enum {
    SP_ANCHOR_TOP_LEFT     = 0,
    SP_ANCHOR_TOP          = 1,
    SP_ANCHOR_TOP_RIGHT    = 2,
    SP_ANCHOR_LEFT         = 3,
    SP_ANCHOR_CENTER       = 4,
    SP_ANCHOR_RIGHT        = 5,
    SP_ANCHOR_BOTTOM_LEFT  = 6,
    SP_ANCHOR_BOTTOM       = 7,
    SP_ANCHOR_BOTTOM_RIGHT = 8
};

enum {
    SP_EXT_TRANSPARENT = 0,
    SP_EXT_WHITE       = 1,
    SP_EXT_BLACK       = 2,
    SP_EXT_FOREGROUND  = 3,
    SP_EXT_BACKGROUND  = 4
};

typedef struct {
    int cur_w;           /* current document width */
    int cur_h;           /* current document height */
    int new_w;           /* absolute width (1..8192) when relative==0, else delta */
    int new_h;           /* absolute height (1..8192) when relative==0, else delta */
    int relative;        /* 0=absolute, 1=relative delta */
    int anchor;          /* SP_ANCHOR_* (0..8, default 4=center) */
    int extension_color; /* SP_EXT_* (default 0=Transparent; engine currently supports Transparent only) */
} SpCanvasSizeModel;

void sp_canvassize_init(SpCanvasSizeModel *m, int cur_w, int cur_h);
int  sp_canvassize_clamp_dim(int d);
void sp_canvassize_set_relative(SpCanvasSizeModel *m, int relative);
void sp_canvassize_effective_dims(const SpCanvasSizeModel *m, int *out_w, int *out_h);
const char *sp_canvassize_anchor_key(int anchor_idx);
int  sp_canvassize_anchor_from_key(const char *key);
const char *sp_canvassize_ext_label(int ext_idx);

/* Matches engine/src/engine.rs exec_document_canvas_size translation offsets verbatim. */
void sp_canvassize_anchor_offset(int cur_w, int cur_h, int new_w, int new_h,
                                 int anchor_idx, int *out_dx, int *out_dy);

/* 3x3 anchor grid hit test: returns 0..8 or -1 if outside grid. */
int  sp_canvassize_hit_anchor(int grid_x, int grid_y, int cell_size, int px, int py);

/* Safe decimal integer parser for TENew input fields. Returns 1 on valid integer. */
int  sp_canvassize_parse_dim_str(const char *s, int allow_neg, int *out_val);

/* Exact JSON encoding matching apps/SheepPhoto/engine/src/engine.rs (zero %f/%llu). */
int  sp_canvassize_encode_params_json(const SpCanvasSizeModel *m, char *out, size_t cap);
int  sp_canvassize_encode_exec_json(const SpCanvasSizeModel *m, char *out, size_t cap);

#if !defined(SP_HOST_TEST)
#include <Multiverse.h>

typedef struct {
    void *user;
    unsigned (*on_cooperative_idle)(void *user);
    void (*on_update)(void *user, WindowPtr win);
} SpCanvasSizeCallbacks;

/* Runs native movableDBoxProc Canvas Size dialog. Returns 1 on OK, 0 on Cancel. */
int  sp_canvassize_run_modal(SpCanvasSizeModel *m, SpAppState *st,
                             const SpCanvasSizeCallbacks *cb);
#endif

#ifdef __cplusplus
}
#endif

#endif /* SHEEPPHOTO_CANVASSIZE_H */
