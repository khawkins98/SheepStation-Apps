#include "shui_menu.h"

#include <stdio.h>
#include <string.h>

#if !defined(SHUI_HOST_TEST)
#include <Multiverse.h>
#endif

const ShuiMenu *shui_menu_find_by_id(const ShuiManifest *m, int menu_id)
{
    uint16_t i;
    if (!m) return NULL;
    for (i = 0; i < m->menu_count; ++i) {
        if ((int)m->menus[i].menu_id == menu_id) {
            return &m->menus[i];
        }
    }
    return NULL;
}

const ShuiMenu *shui_menu_find_by_str_id(const ShuiManifest *m, const char *id)
{
    uint16_t i;
    if (!m || !id) return NULL;
    for (i = 0; i < m->menu_count; ++i) {
        if (strcmp(m->menus[i].id, id) == 0) {
            return &m->menus[i];
        }
    }
    return NULL;
}

const ShuiMenuItem *shui_menu_find_item_by_cmd(
    const ShuiManifest *m,
    uint32_t cmd,
    const ShuiMenu **out_menu,
    uint16_t *out_index)
{
    uint16_t i, j;
    if (!m || cmd == 0u) return NULL;
    for (i = 0; i < m->menu_count; ++i) {
        const ShuiMenu *menu = &m->menus[i];
        for (j = 0; j < menu->item_count; ++j) {
            uint16_t slot = (uint16_t)(menu->item_start + j);
            if (slot >= m->menu_item_count) break;
            if (m->menu_items[slot].kind == SHUI_MENU_KIND_ITEM &&
                m->menu_items[slot].cmd == cmd) {
                if (out_menu) *out_menu = menu;
                if (out_index) *out_index = j;
                return &m->menu_items[slot];
            }
        }
    }
    return NULL;
}

uint32_t shui_menu_lookup_cmd(
    const ShuiManifest *m,
    int menu_id,
    int one_based_item_index)
{
    const ShuiMenu *menu;
    uint16_t slot;
    if (!m || one_based_item_index < 1) return 0u;
    menu = shui_menu_find_by_id(m, menu_id);
    if (!menu || (uint16_t)one_based_item_index > menu->item_count) return 0u;
    slot = (uint16_t)(menu->item_start + (uint16_t)(one_based_item_index - 1));
    if (slot >= m->menu_item_count) return 0u;
    if (m->menu_items[slot].kind != SHUI_MENU_KIND_ITEM) return 0u;
    return m->menu_items[slot].cmd;
}

int shui_menu_item_enabled(
    const ShuiMenuItem *item,
    const ShuiBitmask *enable_bits,
    int session_ready)
{
    if (!item) return 0;
    if (item->kind == SHUI_MENU_KIND_SEPARATOR ||
        item->kind == SHUI_MENU_KIND_HEADER) {
        return 0;
    }
    if (item->kind == SHUI_MENU_KIND_SUBMENU) {
        return 1;
    }
    if (item->enable_bit >= 0) {
        return shui_bitmask_get(enable_bits, (uint16_t)item->enable_bit);
    }
    return session_ready ? 1 : 0;
}

int shui_menu_item_checked(
    const ShuiMenuItem *item,
    const ShuiBitmask *check_bits)
{
    if (!item || item->kind != SHUI_MENU_KIND_ITEM || item->check_bit < 0) {
        return 0;
    }
    return shui_bitmask_get(check_bits, (uint16_t)item->check_bit);
}

int shui_menu_validate_all(const ShuiManifest *m)
{
    uint8_t seen_ids[113];
    uint16_t top_count = 0;
    uint16_t i;

    if (!m) return 0;
    if (m->menu_count == 0u || m->menu_count > SHUI_MENU_MAX_TOTAL) return 0;
    memset(seen_ids, 0, sizeof(seen_ids));

    for (i = 0; i < m->menu_count; ++i) {
        const ShuiMenu *menu = &m->menus[i];
        int mid = (int)menu->menu_id;
        if (mid == SHUI_MENU_ID_APPLE) return 0;
        if (mid >= SHUI_POPUP_ID_MIN && mid <= SHUI_POPUP_ID_MAX) return 0;
        if (mid < SHUI_MENU_ID_MIN || mid > SHUI_MENU_ID_MAX) return 0;
        if ((seen_ids[mid / 8] >> (mid % 8)) & 1) return 0;
        seen_ids[mid / 8] |= (uint8_t)(1u << (mid % 8));

        if (menu->item_count > SHUI_MENU_MAX_ITEMS) return 0;
        if ((uint32_t)menu->item_start + (uint32_t)menu->item_count > m->menu_item_count) {
            return 0;
        }
        if (!menu->is_submenu) top_count++;
    }

    if (top_count == 0u || top_count > SHUI_MENU_MAX_TOPLEVEL) return 0;
    return 1;
}

int shui_menu_parse_shortcut(
    const char *shortcut,
    char *out_key,
    uint8_t *out_mods)
{
    const char *p = shortcut;
    uint8_t mods = 0u;
    if (out_key) *out_key = '\0';
    if (out_mods) *out_mods = 0u;
    if (!shortcut || !shortcut[0]) return 0;

    for (;;) {
        if (strncmp(p, "Shift+", 6) == 0) {
            mods |= SHUI_MOD_SHIFT;
            p += 6;
        } else if (strncmp(p, "Opt+", 4) == 0) {
            mods |= SHUI_MOD_OPT;
            p += 4;
        } else if (strncmp(p, "Ctrl+", 5) == 0) {
            mods |= SHUI_MOD_CTRL;
            p += 5;
        } else if (strncmp(p, "Cmd+", 4) == 0) {
            p += 4;
        } else {
            break;
        }
    }

    if (p[0] >= 0x21 && p[0] <= 0x7E && p[1] == '\0') {
        if (out_key) *out_key = p[0];
        if (out_mods) *out_mods = mods;
        return 1;
    }
    return 0;
}

#if !defined(SHUI_HOST_TEST)

static MenuHandle s_installed_menus[SHUI_MENU_MAX_TOTAL + 1u];
static int16_t    s_installed_ids[SHUI_MENU_MAX_TOTAL + 1u];
static uint16_t   s_installed_count = 0u;

static void shui_c_to_pstr(const char *src, Str255 dst)
{
    size_t n = src ? strlen(src) : 0u;
    if (n > 255u) n = 255u;
    dst[0] = (unsigned char)n;
    if (n > 0u) memcpy(dst + 1, src, n);
}

static MenuHandle find_installed_menu(int16_t menu_id)
{
    uint16_t i;
    for (i = 0; i < s_installed_count; ++i) {
        if (s_installed_ids[i] == menu_id) {
            return s_installed_menus[i];
        }
    }
    return NULL;
}

void shui_menu_dispose_mac(void)
{
    uint16_t i;
    /* Dispose ONLY menus owned by this module; never call ClearMenuBar()
       and never touch reserved popup menu IDs (900..999). */
    for (i = 0; i < s_installed_count; ++i) {
        int16_t mid = s_installed_ids[i];
        if (mid >= SHUI_POPUP_ID_MIN && mid <= SHUI_POPUP_ID_MAX) {
            continue;
        }
        if (mid != 0) {
            DeleteMenu(mid);
        }
        if (s_installed_menus[i]) {
            DisposeMenu(s_installed_menus[i]);
            s_installed_menus[i] = NULL;
        }
        s_installed_ids[i] = 0;
    }
    s_installed_count = 0u;
}

void shui_menu_install_mac(const ShuiManifest *m, const char *about_label)
{
    Str255 pstr;
    MenuHandle apple_mh;
    uint16_t i, j;

    if (!m || !shui_menu_validate_all(m)) return;
    shui_menu_dispose_mac();

    /* Install Apple menu (128). */
    shui_c_to_pstr("\024", pstr);
    apple_mh = NewMenu((short)SHUI_MENU_ID_APPLE, pstr);
    if (apple_mh && s_installed_count < SHUI_MENU_MAX_TOTAL + 1u) {
        char abuf[64];
        if (about_label && about_label[0]) {
            shui_utf8_to_macroman(about_label, abuf, sizeof(abuf));
        } else {
            snprintf(abuf, sizeof(abuf), "About %s\xC9", m->app_name);
        }
        shui_c_to_pstr(abuf, pstr);
        AppendMenu(apple_mh, (ConstStr255Param)"\001 ");
        SetMenuItemText(apple_mh, 1, pstr);
        AppendMenu(apple_mh, (ConstStr255Param)"\002(-");
        AppendResMenu(apple_mh, 'DRVR');
        InsertMenu(apple_mh, 0);
        s_installed_menus[s_installed_count] = apple_mh;
        s_installed_ids[s_installed_count] = (int16_t)SHUI_MENU_ID_APPLE;
        s_installed_count++;
    }

    /* Install 1..12 top-level menus and hierarchical submenus (129..899). */
    for (i = 0; i < m->menu_count && s_installed_count < SHUI_MENU_MAX_TOTAL + 1u; ++i) {
        const ShuiMenu *md = &m->menus[i];
        MenuHandle mh;
        if (md->menu_id < SHUI_MENU_ID_MIN || md->menu_id > SHUI_MENU_ID_MAX) {
            continue;
        }
        shui_c_to_pstr(md->label, pstr);
        mh = NewMenu((short)md->menu_id, pstr);
        if (!mh) continue;

        for (j = 0; j < md->item_count && j < SHUI_MENU_MAX_ITEMS; ++j) {
            uint16_t slot = (uint16_t)(md->item_start + j);
            const ShuiMenuItem *it;
            short item_idx = (short)(j + 1u);
            if (slot >= m->menu_item_count) break;
            it = &m->menu_items[slot];

            if (it->kind == SHUI_MENU_KIND_SEPARATOR) {
                AppendMenu(mh, (ConstStr255Param)"\002(-");
            } else {
                char key = '\0';
                uint8_t mods = 0u;
                /* Use SetMenuItemText so literal '-', '/', ';', '^', '!', '<', '('
                   never trigger Menu Manager metacharacter parsing. */
                shui_c_to_pstr(it->label, pstr);
                AppendMenu(mh, (ConstStr255Param)"\001 ");
                SetMenuItemText(mh, item_idx, pstr);

                if (it->kind == SHUI_MENU_KIND_SUBMENU && it->submenu_id != 0) {
                    /* SetItemMark stores a single-byte CharParameter (1..255);
                       guard IDs > 255 to avoid silent truncation. */
                    if (it->submenu_id >= SHUI_MENU_ID_MIN && it->submenu_id <= 255) {
                        SetItemCmd(mh, item_idx, 0x1B);
                        SetItemMark(mh, item_idx, (short)it->submenu_id);
                    } else {
                        DisableItem(mh, item_idx);
                    }
                } else if (it->kind == SHUI_MENU_KIND_HEADER) {
                    DisableItem(mh, item_idx);
                } else if (it->kind == SHUI_MENU_KIND_ITEM &&
                           shui_menu_parse_shortcut(it->shortcut, &key, &mods)) {
                    SetItemCmd(mh, item_idx, (short)(unsigned char)key);
                    (void)mods;
                }
            }
        }

        InsertMenu(mh, md->is_submenu ? -1 : 0);
        s_installed_menus[s_installed_count] = mh;
        s_installed_ids[s_installed_count] = md->menu_id;
        s_installed_count++;
    }
    DrawMenuBar();
}

void shui_menu_sync_mac(
    const ShuiManifest *m,
    const ShuiBitmask *enable_bits,
    const ShuiBitmask *check_bits,
    int session_ready)
{
    uint16_t i, j;
    if (!m) return;
    for (i = 0; i < m->menu_count; ++i) {
        const ShuiMenu *md = &m->menus[i];
        MenuHandle mh = find_installed_menu(md->menu_id);
        if (!mh) continue;
        for (j = 0; j < md->item_count && j < SHUI_MENU_MAX_ITEMS; ++j) {
            uint16_t slot = (uint16_t)(md->item_start + j);
            const ShuiMenuItem *it;
            short item_idx = (short)(j + 1u);
            if (slot >= m->menu_item_count) break;
            it = &m->menu_items[slot];

            if (shui_menu_item_enabled(it, enable_bits, session_ready)) {
                EnableItem(mh, item_idx);
            } else {
                DisableItem(mh, item_idx);
            }
            if (it->kind == SHUI_MENU_KIND_ITEM && it->check_bit >= 0) {
                CheckItem(mh, item_idx,
                          (Boolean)(shui_menu_item_checked(it, check_bits) ? true : false));
            }
        }
    }
}

uint32_t shui_menu_decode_select(
    const ShuiManifest *m,
    long menu_select_result,
    int *out_is_about)
{
    int16_t menu_id = (int16_t)((menu_select_result >> 16) & 0xFFFF);
    int16_t item_idx = (int16_t)(menu_select_result & 0xFFFF);
    if (out_is_about) *out_is_about = 0;
    if (menu_id == 0 || item_idx <= 0) return 0u;
    if (menu_id == SHUI_MENU_ID_APPLE && item_idx == 1) {
        if (out_is_about) *out_is_about = 1;
        return 0u;
    }
    return shui_menu_lookup_cmd(m, (int)menu_id, (int)item_idx);
}

#endif /* !SHUI_HOST_TEST */
