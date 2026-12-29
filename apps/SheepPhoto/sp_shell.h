#ifndef SHEEPPHOTO_SHELL_H
#define SHEEPPHOTO_SHELL_H

#include "sp_color_ui.h"
#include "sp_docwin.h"
#include "sp_info_ui.h"
#include "sp_layers_ui.h"
#include "sp_menus.h"
#include "sp_state.h"
#include "sp_tools_ui.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Appearance Manager & Floating-Palette Event Shell for SheepPhoto.
 *
 * Calls RegisterAppearanceClient() + InitFloatingWindows() so floating
 * palettes stay cleanly above the document window and hide/restore on
 * suspendEvt/resumeEvt. Wraps MenuSelect / Nav* / ColorPicker with strict
 * modal idle pause guards (sp_state_modal_enter/exit).
 *
 * Exposes a clean multi-document table (SpDocWindow docs[SP_DOCWIN_MAX_DOCS]
 * + active-doc pointer) so M3 multi-document windows plug in cleanly.
 */

#if !defined(SP_HOST_TEST)
#include <Multiverse.h>

typedef struct {
    void *user;
    SpAppState      *state;
    SpMenuModel     *menu_model;
    SpSchemaCatalog *schema;
    int (*engine_ready)(void *user);
    const char *(*phase_label)(void *user);
    unsigned (*on_idle)(void *user);
    void (*on_command)(void *user, int cmd_id);
    void (*on_canvas_click)(void *user, Point local, unsigned modifiers);
    void (*on_cursor_moved)(void *user, int doc_x, int doc_y);
    void (*on_guide_add)(void *user, char axis, int doc_pos);
    void (*on_space_spring)(void *user, int is_down);
    void (*on_open_doc)(void *user, const FSSpec *spec);
    void (*on_zoom_set)(void *user, int zoom_pct);
    void (*on_pan_set)(void *user, int pan_x, int pan_y);
    void (*on_color_changed)(void *user);
    void (*on_key)(void *user, int ch, unsigned modifiers);
    void (*on_scroll_changed)(void *user, SpDocWindow *dw);
    int  (*on_may_close)(void *user, int interactive);
    int  (*on_may_close_doc)(void *user, uint32_t slot_idx, int interactive);
    void (*on_doc_activated)(void *user, uint32_t slot_idx);
    SpAppState *(*on_doc_state)(void *user, uint32_t slot_idx);
    void (*on_dispose)(void *user);
    SpLayersCallbacks layers_cb;
} SpShellConfig;

int  sp_shell_init_mac(const SpShellConfig *cfg, const SpLayout *layout,
                       const char *doc_title);
void sp_shell_run_mac(void);
void sp_shell_request_quit_mac(void);
void sp_shell_set_state_mac(SpAppState *st);
void sp_shell_handle_update_mac(WindowPtr w);
SpDocWindow *sp_shell_active_doc_mac(void);
int          sp_shell_active_doc_idx_mac(void);
SpDocWindow *sp_shell_doc_slot_mac(uint32_t idx);
int          sp_shell_open_doc_slot_mac(const char *title, const SpLayout *layout);
void         sp_shell_activate_doc_mac(uint32_t idx);
void         sp_shell_close_doc_slot_mac(uint32_t idx);
uint32_t     sp_shell_list_open_docs_mac(const char *out_titles[SP_DOCWIN_MAX_DOCS],
                                         int out_slots[SP_DOCWIN_MAX_DOCS]);
void sp_shell_sync_menus_mac(void);
void sp_shell_refresh_all_mac(void);
void sp_shell_ensure_doc_hilite_mac(void);
void sp_shell_set_palette_visible_mac(int palette_cmd_id, int visible);
void sp_shell_sync_palette_flags_mac(SpAppState *st);
void sp_shell_reset_layout_mac(const SpLayout *layout);
#endif

#ifdef __cplusplus
}
#endif

#endif /* SHEEPPHOTO_SHELL_H */
