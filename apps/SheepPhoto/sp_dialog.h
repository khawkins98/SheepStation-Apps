#ifndef SHEEPPHOTO_DIALOG_H
#define SHEEPPHOTO_DIALOG_H

#include "sp_state.h"

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Schema-driven Classic Mac OS 9 Appearance Manager dialog engine for SheepPhoto.
 *
 * Pure-C11 catalog parsing, bounded OP_SCHEMA pagination (<= 65536 B/page),
 * layout height clamping (<= 380 px for 640x480), and JSON encoding (strictly
 * via sp_fmt_fixed / sp_fmt_u64, NEVER snprintf %f/%g/%lld/%llu) are compiled
 * unconditionally and host-tested. The Classic movableDBoxProc UI is compiled
 * when SP_HOST_TEST is not defined.
 */

#define SP_SCHEMA_MAX_CMDS        256u
#define SP_SCHEMA_MAX_PARAMS      896u
#define SP_SCHEMA_MAX_CHOICES     512u
#define SP_SCHEMA_CHOICE_POOL     4096u
#define SP_SCHEMA_PAGE_LIMIT      16u
#define SP_SCHEMA_MAX_REPLY_BYTES 65536u

#define SP_SCHEMA_ID_MAX          48u
#define SP_SCHEMA_LABEL_MAX       32u
#define SP_SCHEMA_GROUP_MAX       24u
#define SP_SCHEMA_KEY_MAX         28u
#define SP_SCHEMA_UNIT_MAX        8u

#define SP_DIALOG_MAX_PARAMS      24u
#define SP_DIALOG_MAX_HEIGHT      380
#define SP_DIALOG_DEFAULT_WIDTH   360
#define SP_DIALOG_ROW_HEIGHT      28
#define SP_DIALOG_HEADER_HEIGHT   34
#define SP_DIALOG_FOOTER_HEIGHT   44
#define SP_DIALOG_TEXT_MAX        64u

/* Appearance Manager / ControlsLib CDEF procIDs (declared explicitly for Multiversal). */
#define SP_CTRL_PUSH_BUTTON       368
#define SP_CTRL_CHECK_BOX         369
#define SP_CTRL_SLIDER            50  /* kControlSliderProc (48) + kControlSliderLiveFeedback (2) */
#define SP_CTRL_POPUP_BUTTON      400
#define SP_CTRL_BEVEL_SMALL       32

/* Type Tool (M3 layer.addText / layer.editText) dialog limits. */
#define SP_TEXT_MAX_BYTES         256u
#define SP_TEXT_MAX_LINES         64u

typedef enum {
    SP_CAT_UNKNOWN    = 0,
    SP_CAT_DOCUMENT   = 1,
    SP_CAT_LAYER      = 2,
    SP_CAT_SELECT     = 3,
    SP_CAT_TOOL       = 4,
    SP_CAT_ADJUSTMENT = 5,
    SP_CAT_FILTER     = 6,
    SP_CAT_GALLERY    = 7,
    SP_CAT_VIEW       = 8,
    SP_CAT_HISTORY    = 9,
    SP_CAT_EDIT       = 10,
    SP_CAT_TRANSFORM  = 11,
    SP_CAT_VECTOR     = 12,
    SP_CAT_LIQUIFY    = 13,
    SP_CAT_ACTION     = 14
} SpSchemaCategory;

typedef enum {
    SP_PT_RANGE  = 0,
    SP_PT_INT    = 1,
    SP_PT_NUMBER = 2,
    SP_PT_BOOL   = 3,
    SP_PT_CHOICE = 4,
    SP_PT_COLOR  = 5,
    SP_PT_TEXT   = 6,
    SP_PT_JSON   = 7
} SpParamType;

typedef struct {
    char     key[SP_SCHEMA_KEY_MAX];
    char     unit[SP_SCHEMA_UNIT_MAX];
    uint8_t  type;           /* SpParamType */
    uint8_t  optional;
    uint8_t  def_bool;
    uint8_t  def_choice_idx;
    uint8_t  choice_count;
    uint8_t  pad0;
    uint16_t choice_start;
    float    min_val;
    float    max_val;
    float    def_val;
} SpSchemaParam;

typedef struct {
    char     id[SP_SCHEMA_ID_MAX];
    char     label[SP_SCHEMA_LABEL_MAX];
    char     menu_group[SP_SCHEMA_GROUP_MAX];
    uint8_t  category;       /* SpSchemaCategory */
    uint8_t  param_count;
    uint16_t param_start;
} SpSchemaCmd;

typedef struct {
    uint16_t cmd_count;
    uint16_t param_count;
    uint16_t choice_count;
    uint16_t choice_pool_used;
    uint32_t expected_total;
    uint32_t next_offset;
    int      complete;
    SpSchemaCmd   cmds[SP_SCHEMA_MAX_CMDS];
    SpSchemaParam params[SP_SCHEMA_MAX_PARAMS];
    uint16_t      choice_offsets[SP_SCHEMA_MAX_CHOICES];
    char          choice_pool[SP_SCHEMA_CHOICE_POOL];
} SpSchemaCatalog;

typedef struct {
    float   num_val;
    int     bool_val;
    int     choice_idx;
    uint8_t rgba[4];
    char    text_val[SP_DIALOG_TEXT_MAX];
} SpDialogValue;

typedef struct {
    int x, y, w, h;
} SpDialogRect;

typedef struct {
    const SpSchemaCatalog *catalog;
    const SpSchemaCmd     *cmd;
    uint32_t param_count;
    uint32_t param_indices[SP_DIALOG_MAX_PARAMS]; /* index into cmd's params [0..cmd->param_count) */
    SpDialogValue values[SP_DIALOG_MAX_PARAMS];
    int page;
    int page_count;
    int per_page;
    int width;
    int height;
    int preview_enabled;
    int supports_preview;
    SpDialogRect rows[SP_DIALOG_MAX_PARAMS];
    SpDialogRect preview_chk;
    SpDialogRect prev_btn;
    SpDialogRect next_btn;
    SpDialogRect reset_btn;
    SpDialogRect cancel_btn;
    SpDialogRect ok_btn;
} SpDialogModel;

/* Pure-C11 catalog lifecycle & bounded OP_SCHEMA paging. */
void sp_schema_init(SpSchemaCatalog *cat);
int  sp_schema_fmt_page_req(char *out, size_t cap, uint32_t offset, uint32_t limit);
int  sp_schema_parse_page(SpSchemaCatalog *cat, const char *json, size_t len,
                          uint32_t *out_next_offset, int *out_has_more);
int  sp_schema_find_cmd(const SpSchemaCatalog *cat, const char *id);
const char *sp_schema_choice_str(const SpSchemaCatalog *cat,
                                 const SpSchemaParam *p, uint32_t idx);
SpSchemaCategory sp_schema_parse_category(const char *s);

/* Pure-C11 dialog model, 640x480 pagination, and JSON encoding. */
int  sp_dialog_model_init(SpDialogModel *m, const SpSchemaCatalog *cat,
                          const SpSchemaCmd *cmd, int screen_w, int screen_h);
void sp_dialog_model_reset_defaults(SpDialogModel *m);
void sp_dialog_model_set_page(SpDialogModel *m, int page);
void sp_dialog_format_value(const SpSchemaParam *p, const SpDialogValue *v,
                            char *out, size_t cap);
int  sp_dialog_encode_params_json(const SpDialogModel *m, char *out, size_t cap);
int  sp_dialog_encode_exec_json(const SpDialogModel *m, char *out, size_t cap,
                                const char *coalesce_key);
int  sp_dialog_encode_preview_json(const SpDialogModel *m, char *out, size_t cap);

/* Built-in lightweight synthetic command specs (New Document / Export options / Rename). */
const SpSchemaCmd *sp_dialog_builtin_export_cmd(uint32_t export_kind,
                                                SpSchemaCatalog *scratch);
const SpSchemaCmd *sp_dialog_builtin_new_doc_cmd(SpSchemaCatalog *scratch);
const SpSchemaCmd *sp_dialog_builtin_rename_cmd(SpSchemaCatalog *scratch);

/* Type Tool (T) modal model & encoder (layer.addText / layer.editText). */
typedef struct {
    int      is_edit;
    uint64_t layer_id;
    char     text[SP_TEXT_MAX_BYTES + 1u];
    int      size_pt;     /* 4..512 */
    int      weight;      /* 400, 500, 600, 700 */
    int      align;       /* 0=left, 1=center, 2=right */
    float    doc_x;
    float    doc_y;
    uint8_t  rgba[4];
} SpTextDlgModel;

void sp_text_dlg_init(SpTextDlgModel *m, int is_edit, uint64_t layer_id,
                      float doc_x, float doc_y, const uint8_t rgba[4]);
/* Matches engine.rs validate_text_input: rejects ctrl chars except \n,\r,\t, rejects 0x7F, <=256B, <=64 lines. */
int  sp_text_validate_input(const char *s);
int  sp_text_dlg_encode_exec_json(const SpTextDlgModel *m, char *out, size_t cap);

#if !defined(SP_HOST_TEST)
#include <Multiverse.h>
typedef struct {
    void *user;
    /* Called when Preview toggles ON or a slider/choice settles (debounced). */
    void (*on_preview_set)(void *user, const char *preview_exec_json, uint32_t json_len);
    /* Called when Preview toggles OFF, Cancel is pressed, or dialog closes without OK. */
    void (*on_preview_clear)(void *user);
    /* Called repeatedly inside the cooperative preview modal loop so engine tiles paint. */
    unsigned (*on_cooperative_idle)(void *user);
    /* Called when an underlying window receives updateEvt during the modal loop. */
    void (*on_update)(void *user, WindowPtr win);
    /* Optional native Mac OS 9 ColorPickerLib modal helper. */
    int (*pick_color)(void *user, const char *prompt, uint8_t io_rgba[4]);
} SpDialogCallbacks;

/* Runs a native movableDBoxProc modal dialog. Returns 1 on OK, 0 on Cancel.
   Caller owns sending the final OP_EXEC JSON built by sp_dialog_encode_exec_json(). */
int sp_dialog_run_modal(SpDialogModel *m, SpAppState *st,
                        const SpDialogCallbacks *cb);

/* Runs native movableDBoxProc Type Tool dialog (TextEdit input, size, weight, align, color).
   Returns 1 on OK with valid non-control text, 0 on Cancel. */
int sp_text_dlg_run_modal(SpTextDlgModel *m, SpAppState *st,
                          const SpDialogCallbacks *cb);
#endif

#ifdef __cplusplus
}
#endif

#endif /* SHEEPPHOTO_DIALOG_H */
