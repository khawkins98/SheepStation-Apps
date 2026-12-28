#ifndef SHEEPPHOTO_MENUS_H
#define SHEEPPHOTO_MENUS_H

#include "sp_dialog.h"
#include "sp_state.h"

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Full Classic Mac OS 9 menu bar + dynamic hierarchical submenus for SheepPhoto.
 *
 * Top-level menus (11): Apple | File | Edit | Image | Layer | Type | Select |
 *                       Filter | View | Window | Help
 * (Apple menu 128 + exact upstream PhotoCraft 10 application menus.)
 * HARD CLASSIC LIMIT: Every top-level menu AND every hierarchical submenu strictly
 * enforces item_count <= 31 (Classic 32-bit MenuRecord.enableFlags).
 * Zero-palette usability: every tool, layer, type, selection, view, adjustment,
 * and filter command is reachable directly from the menu bar even with all
 * palettes closed.
 */

#define SP_MENU_MAX_ITEMS     31u
#define SP_MENU_MAX_MENUS     48u
#define SP_MENU_TITLE_MAX     32u
#define SP_MENU_LABEL_MAX     44u

/* Top-level Menu IDs. */
#define SP_MID_APPLE          128
#define SP_MID_FILE           129
#define SP_MID_EDIT           130
#define SP_MID_IMAGE          131
#define SP_MID_LAYER          132
#define SP_MID_SELECT         133
#define SP_MID_FILTER         134
#define SP_MID_VIEW           135
#define SP_MID_WINDOW         136
#define SP_MID_TYPE           137
#define SP_MID_HELP           138

/* Hierarchical submenu IDs (inserted via InsertMenu(sub, -1), hMenuCmd = 0x1B). */
#define SP_MID_SUB_EXPORT     140
#define SP_MID_SUB_ADJUST     141
#define SP_MID_SUB_ROTATE     142
#define SP_MID_SUB_BLEND      143
#define SP_MID_SUB_BLEND_MORE 144
#define SP_MID_SUB_OPACITY    145
#define SP_MID_SUB_MASK       146
#define SP_MID_SUB_ARRANGE    147
#define SP_MID_SUB_SEL_LAYER  148
#define SP_MID_SUB_SEL_MODIFY 149
#define SP_MID_SUB_ZOOM       150
/* M7 submenus strictly inside 151..159 (disjoint from 128..150, 160..179, 900..999). */
#define SP_MID_SUB_TOOLS      151
#define SP_MID_SUB_TOOLS_MORE 152
#define SP_MID_SUB_LAYER_ADJ  153
#define SP_MID_SUB_TYPE_SIZE  154
#define SP_MID_SUB_TYPE_WEIGHT 155
#define SP_MID_SUB_TYPE_ALIGN 156
#define SP_MID_SUB_GUIDES     157
#define SP_MID_SUB_FILT_BASE  160 /* 160..179 for dynamic filter + gallery submenus */

#define SP_CMD_QUIT           32767 /* Matches LabKit.h LabQuit */

typedef struct {
    char label[SP_MENU_LABEL_MAX];
    char key;         /* Optional Cmd-key equivalent, or 0. */
    int  cmd_id;      /* SpCommandId, 0 for separator, or negative submenu marker. */
    int  submenu_id;  /* Nonzero if this item opens a hierarchical submenu (hMenuCmd=0x1B). */
} SpMenuItemDef;

typedef struct {
    int  menu_id;
    int  is_submenu;
    char title[SP_MENU_TITLE_MAX];
    uint32_t item_count;
    SpMenuItemDef items[SP_MENU_MAX_ITEMS];
} SpMenuDef;

typedef struct {
    uint32_t menu_count;
    SpMenuDef menus[SP_MENU_MAX_MENUS];
} SpMenuModel;

/* All 34 upstream PhotoCraft BlendMode labels & canonical names. */
#define SP_BLEND_MODE_COUNT 34u
const char *sp_blend_mode_label(uint32_t idx);
const char *sp_blend_mode_key(uint32_t idx);

/* Zoom preset percentages (25..800%). */
#define SP_ZOOM_PRESET_COUNT 10u
int sp_zoom_preset_pct(uint32_t idx);

/* Pure-C11 menu builder (safe to test on host with real M1 schema.json!). */
int sp_menus_build_model(SpMenuModel *model, const SpSchemaCatalog *cat,
                         const SpAppState *st);
int sp_menus_build_model_ex(SpMenuModel *model, const SpSchemaCatalog *cat,
                            const SpAppState *st,
                            const char *const *doc_titles,
                            const int *doc_slot_ids,
                            uint32_t doc_count,
                            int active_doc_slot);
const SpMenuDef *sp_menus_find(const SpMenuModel *model, int menu_id);
int sp_menus_lookup_cmd(const SpMenuModel *model, int menu_id, int item_index_1based);
/* Returns 1 if every top-level menu and submenu has item_count <= 31. */
int sp_menus_validate_limits(const SpMenuModel *model);

/* Shared single command-availability gate across menus, shortcuts, and palettes. */
int sp_menus_command_enabled(const SpAppState *st, int cmd_id,
                             int engine_ready, const SpSchemaCatalog *cat);

#if !defined(SP_HOST_TEST)
void sp_menus_install_mac(const SpMenuModel *model);
void sp_menus_dispose_mac(void);
void sp_menus_sync_mac(const SpMenuModel *model, const SpAppState *st,
                       int engine_ready, const SpSchemaCatalog *cat);
void sp_menus_sync_mac_ex(const SpMenuModel *model, const SpAppState *st,
                          int engine_ready, const SpSchemaCatalog *cat,
                          int active_doc_slot);
int  sp_menus_resolve_choice_mac(const SpMenuModel *model, long menu_choice);
#endif

#ifdef __cplusplus
}
#endif

#endif /* SHEEPPHOTO_MENUS_H */
