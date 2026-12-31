#ifndef SHUI_MENU_H
#define SHUI_MENU_H

#include "shui_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * SheepHybridUI 1.0 menu lookup, validation, and Classic Mac OS 9 Menu Manager
 * installer/syncer/disposer.
 *
 * Pure-C11 helpers are always compiled. Classic Toolbox routines compile only
 * when SHUI_HOST_TEST is not defined.
 */

/* Always-compiled pure-C11 helpers. */
const ShuiMenu *shui_menu_find_by_id(const ShuiManifest *m, int menu_id);
const ShuiMenu *shui_menu_find_by_str_id(const ShuiManifest *m, const char *id);
const ShuiMenuItem *shui_menu_find_item_by_cmd(
    const ShuiManifest *m,
    uint32_t cmd,
    const ShuiMenu **out_menu,
    uint16_t *out_index);
uint32_t shui_menu_lookup_cmd(
    const ShuiManifest *m,
    int menu_id,
    int one_based_item_index);

int shui_menu_item_enabled(
    const ShuiMenuItem *item,
    const ShuiBitmask *enable_bits,
    int session_ready);
int shui_menu_item_checked(
    const ShuiMenuItem *item,
    const ShuiBitmask *check_bits);

/* Returns 1 if all menus obey 1..12 top-level, <= 64 total, <= 31 items,
   and unique IDs strictly inside 129..899 (never 128 or 900..999). */
int shui_menu_validate_all(const ShuiManifest *m);

/* Parses shortcut notation such as "S", "Shift+Z", "Opt+K", "Cmd+Shift+S".
   Returns 1 if a key equivalent was parsed, 0 otherwise. */
int shui_menu_parse_shortcut(
    const char *shortcut,
    char *out_key,
    uint8_t *out_mods);

/* Classic Mac OS 9 Menu Manager integration. */
#if !defined(SHUI_HOST_TEST)
void shui_menu_install_mac(const ShuiManifest *m, const char *about_label);
void shui_menu_sync_mac(
    const ShuiManifest *m,
    const ShuiBitmask *enable_bits,
    const ShuiBitmask *check_bits,
    int session_ready);
void shui_menu_dispose_mac(void);
uint32_t shui_menu_decode_select(
    const ShuiManifest *m,
    long menu_select_result,
    int *out_is_about);
#endif

#ifdef __cplusplus
}
#endif

#endif /* SHUI_MENU_H */
