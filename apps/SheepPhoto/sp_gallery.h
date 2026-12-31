#ifndef SHEEPPHOTO_GALLERY_H
#define SHEEPPHOTO_GALLERY_H

#include "sp_dialog.h"
#include "sp_state.h"

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Custom Classic Mac OS 9 split Filter Gallery browser dialog for SheepPhoto.
 *
 * Driven entirely by SpSchemaCatalog (all 47 SP_CAT_GALLERY filters across
 * all 6 categories matching schema.json: Artistic, Brush Strokes, Distort,
 * Sketch, Stylize, Texture). Pure-C11 category/filter indexing, list-row
 * hit testing, and parameter model management (reusing SpDialogModel JSON
 * encoding so every key/bound/choice matches OP_SCHEMA verbatim).
 *
 * Movable-modal split UI fits cleanly inside 640x480 (520 x 372 <= 380 px).
 */

#define SP_GALLERY_DLG_W        520
#define SP_GALLERY_DLG_H        372
#define SP_GALLERY_CAT_COUNT    6
#define SP_GALLERY_MAX_PER_CAT  32

typedef struct {
    const SpSchemaCatalog *catalog;
    int           active_category;                /* 0..5 */
    int           selected_list_idx;              /* 0..list_count-1 */
    int           scroll_top;                     /* first visible list row */
    int           list_count;                     /* filters in active_category */
    int           cmd_indices[SP_GALLERY_MAX_PER_CAT]; /* indices into catalog->cmds[] */
    SpDialogModel dlg;                            /* active filter parameter model */
    int           has_filter;                     /* 1 when dlg.cmd is valid */
    int           preview_enabled;                /* 0 or 1 */
} SpGalleryModel;

int  sp_gallery_category_count(void);
const char *sp_gallery_category_name(int cat_idx);
int  sp_gallery_category_index_for_group(const char *menu_group);
int  sp_gallery_total_filters(const SpSchemaCatalog *cat);
int  sp_gallery_category_filter_count(const SpSchemaCatalog *cat, int cat_idx);

/* Initialize browser against loaded SpSchemaCatalog; optional initial_cmd_id selects filter. */
int  sp_gallery_init(SpGalleryModel *m, const SpSchemaCatalog *cat,
                     const char *initial_cmd_id);
int  sp_gallery_select_category(SpGalleryModel *m, int cat_idx);
int  sp_gallery_select_filter(SpGalleryModel *m, int list_idx);
int  sp_gallery_list_count(const SpGalleryModel *m);
int  sp_gallery_cmd_index(const SpGalleryModel *m, int list_idx);
void sp_gallery_reset_current(SpGalleryModel *m);
int  sp_gallery_hit_list_row(int lx, int ly, int list_left, int list_right,
                             int list_top, int list_bottom, int row_h,
                             int scroll_top, int list_count);

/* Exact JSON encoding via SpDialogModel matching OP_SCHEMA (zero %f/%llu). */
int  sp_gallery_encode_params_json(const SpGalleryModel *m, char *out, size_t cap);
int  sp_gallery_encode_exec_json(const SpGalleryModel *m, char *out, size_t cap);
int  sp_gallery_encode_preview_json(const SpGalleryModel *m, char *out, size_t cap);

#if !defined(SP_HOST_TEST)
#include <Multiverse.h>

typedef struct {
    void *user;
    void (*on_preview_set)(void *user, const char *preview_json, uint32_t json_len);
    void (*on_preview_clear)(void *user);
    unsigned (*on_cooperative_idle)(void *user);
    void (*on_update)(void *user, WindowPtr win);
} SpGalleryCallbacks;

/* Runs native movableDBoxProc split Filter Gallery browser. Returns 1 on OK, 0 on Cancel. */
int  sp_gallery_run_modal(SpGalleryModel *m, SpAppState *st,
                          const SpGalleryCallbacks *cb);
#endif

#ifdef __cplusplus
}
#endif

#endif /* SHEEPPHOTO_GALLERY_H */
