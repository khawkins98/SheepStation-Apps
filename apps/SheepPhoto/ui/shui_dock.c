#include "shui_dock.h"

#include <stdio.h>
#include <string.h>

/*
 * SheepHybridUI 1.0 reusable workspace chrome:
 *   - Flyout Toolbar (2-column default, Shift+key cycle, popup ID 950)
 *   - Tabbed Right-Dock Container (Platinum ThemeBrush 1)
 *   - Thumbnail TreeList (<= 32x32 thumb slot, drag-reorder, inline rename)
 *   - Document Tab Strip (max 4 slots, active highlight, dirty dot, close)
 *   - Contextual Task Bar (context_when evaluation + horizontal action strip)
 *
 * Retro68 formatting invariant: zero %f/%g/%e/%lld/%llu/%zu in snprintf.
 */

static char ascii_upper(char c)
{
    if (c >= 'a' && c <= 'z') return (char)(c - 'a' + 'A');
    return c;
}

/* ========================================================================= */
/* Classic Platinum drawing helpers (Classic Mac OS 9 only)                  */
/* ========================================================================= */

#if !defined(SHUI_HOST_TEST)

/* Non-Carbon AppearanceLib exports omitted from this Multiversal SDK. */
extern pascal LONGINT SetThemeWindowBackground(WindowPtr inWindow, short inBrush, Boolean inUpdate);
extern pascal LONGINT GetThemeBrushAsColor(short inBrush, short inDepth, Boolean inColorDev, RGBColor *outColor);

#define SHUI_COL_INK      0x172139u
#define SHUI_COL_PLATINUM 0xDDDDDDu
#define SHUI_COL_ACTIVE   0xB8C7DCu
#define SHUI_COL_PAPER    0xFFFFFFu
#define SHUI_COL_SHADE    0x888888u
#define SHUI_COL_ACCENT   0x3066AAu
#define SHUI_COL_DIRTY    0xCC5522u
#define SHUI_COL_REC      0xCC2222u

static void shui_color(unsigned long rgb)
{
    RGBColor c;
    c.red   = (unsigned short)(((rgb >> 16) & 0xFFu) * 257u);
    c.green = (unsigned short)(((rgb >> 8) & 0xFFu) * 257u);
    c.blue  = (unsigned short)((rgb & 0xFFu) * 257u);
    RGBForeColor(&c);
}

static void shui_box_fill(short x, short y, short w, short h, unsigned long rgb)
{
    Rect r;
    SetRect(&r, x, y, (short)(x + w), (short)(y + h));
    shui_color(rgb);
    PaintRect(&r);
}

static void shui_bevel(short x, short y, short w, short h, unsigned long body, int down)
{
    unsigned long hi = down ? SHUI_COL_SHADE : SHUI_COL_PAPER;
    unsigned long lo = down ? SHUI_COL_PAPER : SHUI_COL_SHADE;
    shui_box_fill(x, y, w, h, body);
    shui_box_fill(x, y, w, 1, hi);
    shui_box_fill(x, y, 1, h, hi);
    shui_box_fill(x, (short)(y + h - 1), w, 1, lo);
    shui_box_fill((short)(x + w - 1), y, 1, h, lo);
    /* Always restore foreground after bevel(..., 1) because sunken borders
       leave RGBForeColor set to paper (white). */
    shui_color(SHUI_COL_INK);
}

static void shui_pstr(const char *src, Str255 dst)
{
    size_t n = src ? strlen(src) : 0u;
    if (n > 255u) n = 255u;
    dst[0] = (unsigned char)n;
    if (n > 0u) memcpy(dst + 1, src, n);
}

static void shui_draw_label_clipped(short x, short y, short max_w, const char *s)
{
    short len;
    if (!s || max_w <= 4) return;
    len = (short)strlen(s);
    while (len > 0 && TextWidth((Ptr)s, 0, len) > max_w) {
        len--;
    }
    MoveTo(x, y);
    if (len > 0) DrawText((Ptr)s, 0, len);
}

#endif /* !SHUI_HOST_TEST */

/* ========================================================================= */
/* 1. Flyout Toolbar                                                         */
/* ========================================================================= */

void shui_toolbar_init(
    ShuiToolbarState *st,
    const ShuiManifest *m,
    int origin_x,
    int origin_y)
{
    int i;
    if (!st) return;
    memset(st, 0, sizeof(*st));
    st->origin_x = (int16_t)origin_x;
    st->origin_y = (int16_t)origin_y;
    st->cell_w = 28;
    st->cell_h = 26;
    st->pad = 2;
    st->columns = 2;
    st->flyout_open_group = -1;

    if (!m || !m->has_toolbar) return;
    st->columns = (m->toolbar_max_columns >= 1u && m->toolbar_max_columns <= 4u)
                      ? (int)m->toolbar_max_columns
                      : 2;
    st->group_count = (int)m->tool_group_count;
    if (st->group_count > (int)SHUI_MAX_TOOL_GROUPS) {
        st->group_count = (int)SHUI_MAX_TOOL_GROUPS;
    }
    for (i = 0; i < st->group_count; ++i) {
        st->tools_in_group[i] = (uint8_t)m->tool_groups[i].tool_count;
        st->active_tool_in_group[i] = 0u;
    }
}

ShuiRect shui_toolbar_slot_rect(const ShuiToolbarState *st, int group_idx)
{
    ShuiRect r = {0, 0, 0, 0};
    int cols, col, row;
    if (!st || group_idx < 0 || group_idx >= st->group_count) return r;
    cols = (st->columns >= 1) ? st->columns : 2;
    col = group_idx % cols;
    row = group_idx / cols;
    r.x = (int16_t)(st->origin_x + st->pad + col * (st->cell_w + st->pad));
    r.y = (int16_t)(st->origin_y + st->pad + row * (st->cell_h + st->pad));
    r.w = st->cell_w;
    r.h = st->cell_h;
    return r;
}

ShuiRect shui_toolbar_bounds(const ShuiToolbarState *st)
{
    ShuiRect r = {0, 0, 0, 0};
    int cols, rows;
    if (!st || st->group_count <= 0) return r;
    cols = (st->columns >= 1) ? st->columns : 2;
    rows = (st->group_count + cols - 1) / cols;
    r.x = st->origin_x;
    r.y = st->origin_y;
    r.w = (int16_t)(st->pad + cols * (st->cell_w + st->pad));
    r.h = (int16_t)(st->pad + rows * (st->cell_h + st->pad));
    return r;
}

int shui_toolbar_hit_test(const ShuiToolbarState *st, int x, int y)
{
    int i;
    if (!st) return -1;
    for (i = 0; i < st->group_count; ++i) {
        if (shui_rect_contains(shui_toolbar_slot_rect(st, i), x, y)) {
            return i;
        }
    }
    return -1;
}

const ShuiTool *shui_toolbar_group_tool(
    const ShuiToolbarState *st,
    const ShuiManifest *m,
    int group_idx)
{
    const ShuiToolGroup *grp;
    uint16_t idx;
    if (!st || !m || group_idx < 0 || group_idx >= st->group_count) return NULL;
    if (group_idx >= (int)m->tool_group_count) return NULL;
    grp = &m->tool_groups[group_idx];
    if (grp->tool_count == 0u) return NULL;
    idx = (uint16_t)st->active_tool_in_group[group_idx];
    if (idx >= grp->tool_count) idx = 0u;
    if ((uint32_t)grp->tool_start + idx >= m->tool_count) return NULL;
    return &m->tools[grp->tool_start + idx];
}

const ShuiTool *shui_toolbar_active_tool(
    const ShuiToolbarState *st,
    const ShuiManifest *m)
{
    if (!st) return NULL;
    return shui_toolbar_group_tool(st, m, st->active_group);
}

int shui_toolbar_select_tool_id(
    ShuiToolbarState *st,
    const ShuiManifest *m,
    const char *tool_id)
{
    int g;
    uint16_t t;
    if (!st || !m || !tool_id) return 0;
    for (g = 0; g < st->group_count && g < (int)m->tool_group_count; ++g) {
        const ShuiToolGroup *grp = &m->tool_groups[g];
        for (t = 0; t < grp->tool_count; ++t) {
            if ((uint32_t)grp->tool_start + t >= m->tool_count) break;
            if (strcmp(m->tools[grp->tool_start + t].id, tool_id) == 0) {
                st->active_group = g;
                st->active_tool_in_group[g] = (uint8_t)t;
                return 1;
            }
        }
    }
    return 0;
}

int shui_toolbar_cycle_group(ShuiToolbarState *st, int group_idx)
{
    int n;
    if (!st || group_idx < 0 || group_idx >= st->group_count) return -1;
    n = (int)st->tools_in_group[group_idx];
    if (n <= 0) return -1;
    st->active_group = group_idx;
    st->active_tool_in_group[group_idx] =
        (uint8_t)(((int)st->active_tool_in_group[group_idx] + 1) % n);
    return (int)st->active_tool_in_group[group_idx];
}

int shui_toolbar_handle_shift_key(
    ShuiToolbarState *st,
    const ShuiManifest *m,
    char key)
{
    int g;
    uint16_t t;
    char uk = ascii_upper(key);
    if (!st || !m || uk == '\0') return 0;

    for (g = 0; g < st->group_count && g < (int)m->tool_group_count; ++g) {
        const ShuiToolGroup *grp = &m->tool_groups[g];
        for (t = 0; t < grp->tool_count; ++t) {
            const ShuiTool *tool;
            if ((uint32_t)grp->tool_start + t >= m->tool_count) break;
            tool = &m->tools[grp->tool_start + t];
            if (tool->shortcut[0] != '\0' && tool->shortcut[1] == '\0' &&
                ascii_upper(tool->shortcut[0]) == uk) {
                if (st->active_group == g) {
                    shui_toolbar_cycle_group(st, g);
                } else {
                    st->active_group = g;
                    st->active_tool_in_group[g] = (uint8_t)t;
                }
                return 1;
            }
        }
    }
    return 0;
}

int shui_toolbar_should_open_flyout(const ShuiToolbarState *st, int group_idx)
{
    if (!st || group_idx < 0 || group_idx >= st->group_count) return 0;
    return st->tools_in_group[group_idx] > 1u ? 1 : 0;
}

#if !defined(SHUI_HOST_TEST)

void shui_toolbar_draw_mac(const ShuiToolbarState *st, const ShuiManifest *m)
{
    int g;
    if (!st || !m) return;
    TextFont(3);
    TextSize(9);
    TextFace(normal);

    for (g = 0; g < st->group_count; ++g) {
        ShuiRect r = shui_toolbar_slot_rect(st, g);
        const ShuiTool *tool = shui_toolbar_group_tool(st, m, g);
        int active = (g == st->active_group);
        shui_bevel(r.x, r.y, r.w, r.h, active ? SHUI_COL_ACTIVE : SHUI_COL_PLATINUM, active ? 1 : 0);
        shui_color(SHUI_COL_INK);
        if (tool && tool->label[0]) {
            char glyph_ch[2];
            glyph_ch[0] = (tool->shortcut[0] && !tool->shortcut[1])
                              ? tool->shortcut[0]
                              : tool->label[0];
            glyph_ch[1] = '\0';
            MoveTo((short)(r.x + (r.w / 2) - 4), (short)(r.y + (r.h / 2) + 3));
            DrawText((Ptr)glyph_ch, 0, 1);
        }
        if (st->tools_in_group[g] > 1u) {
            /* Small corner indicator marking a flyout tool group. */
            shui_box_fill((short)(r.x + r.w - 5), (short)(r.y + r.h - 5), 3, 3, SHUI_COL_INK);
        }
    }
    shui_color(SHUI_COL_INK);
}

int shui_toolbar_popup_flyout_mac(
    ShuiToolbarState *st,
    const ShuiManifest *m,
    int group_idx,
    int global_h,
    int global_v)
{
    const ShuiToolGroup *grp;
    MenuHandle mh;
    Str255 pstr;
    uint16_t i;
    long sel;
    short picked;

    if (!st || !m || group_idx < 0 || group_idx >= st->group_count) return -1;
    if (group_idx >= (int)m->tool_group_count) return -1;
    grp = &m->tool_groups[group_idx];
    if (grp->tool_count <= 1u || grp->tool_count > SHUI_MENU_MAX_ITEMS) return -1;

    shui_pstr("", pstr);
    mh = NewMenu((short)SHUI_POPUP_FLYOUT_ID, pstr);
    if (!mh) return -1;

    for (i = 0; i < grp->tool_count; ++i) {
        const ShuiTool *t;
        short idx = (short)(i + 1u);
        if ((uint32_t)grp->tool_start + i >= m->tool_count) break;
        t = &m->tools[grp->tool_start + i];
        shui_pstr(t->label, pstr);
        AppendMenu(mh, (ConstStr255Param)"\001 ");
        SetMenuItemText(mh, idx, pstr);
        if (i == st->active_tool_in_group[group_idx]) {
            CheckItem(mh, idx, true);
        }
    }

    InsertMenu(mh, -1);
    st->flyout_open_group = group_idx;
    sel = PopUpMenuSelect(mh, (short)global_v, (short)global_h,
                          (short)(st->active_tool_in_group[group_idx] + 1));
    st->flyout_open_group = -1;
    DeleteMenu((short)SHUI_POPUP_FLYOUT_ID);
    DisposeMenu(mh);

    picked = (short)(sel & 0xFFFF);
    if (picked >= 1 && (uint16_t)picked <= grp->tool_count) {
        st->active_group = group_idx;
        st->active_tool_in_group[group_idx] = (uint8_t)(picked - 1);
        return (int)(picked - 1);
    }
    return -1;
}

#endif /* !SHUI_HOST_TEST */

/* ========================================================================= */
/* 2. Tabbed Right-Dock Container                                            */
/* ========================================================================= */

void shui_dock_init(ShuiDockContainerState *dc, const ShuiManifest *m)
{
    uint16_t i;
    if (!dc) return;
    memset(dc, 0, sizeof(*dc));
    if (!m) return;

    for (i = 0; i < m->dock_panel_count && i < SHUI_MAX_DOCK_PANELS; ++i) {
        const ShuiDockPanel *p = &m->dock_panels[i];
        int gidx = shui_dock_find_group(dc, p->tab_group);
        ShuiDockGroupState *g;
        if (gidx < 0) {
            if (dc->group_count >= (int)SHUI_MAX_DOCK_PANELS) break;
            gidx = dc->group_count++;
            g = &dc->groups[gidx];
            memset(g, 0, sizeof(*g));
            snprintf(g->tab_group, sizeof(g->tab_group), "%s", p->tab_group);
            g->tab_h = 22;
            g->bounds.w = (int16_t)(p->min_width > 0u ? p->min_width : 220u);
            g->bounds.h = (int16_t)(p->min_height > 0u ? p->min_height : 160u);
        } else {
            g = &dc->groups[gidx];
        }
        if (g->panel_count < SHUI_MAX_DOCK_PANELS) {
            g->panel_indices[g->panel_count++] = (uint8_t)i;
        }
    }
}

int shui_dock_find_group(const ShuiDockContainerState *dc, const char *tab_group)
{
    int i;
    if (!dc || !tab_group) return -1;
    for (i = 0; i < dc->group_count; ++i) {
        if (strcmp(dc->groups[i].tab_group, tab_group) == 0) {
            return i;
        }
    }
    return -1;
}

ShuiRect shui_dock_tab_rect(const ShuiDockGroupState *g, int tab_idx)
{
    ShuiRect r = {0, 0, 0, 0};
    int tw;
    if (!g || g->panel_count == 0u || tab_idx < 0 || tab_idx >= (int)g->panel_count) {
        return r;
    }
    tw = g->bounds.w / (int)g->panel_count;
    r.x = (int16_t)(g->bounds.x + tab_idx * tw);
    r.y = g->bounds.y;
    r.w = (int16_t)((tab_idx + 1 == (int)g->panel_count)
                        ? (g->bounds.w - tab_idx * tw)
                        : tw);
    r.h = g->tab_h;
    return r;
}

ShuiRect shui_dock_content_rect(const ShuiDockGroupState *g)
{
    ShuiRect r = {0, 0, 0, 0};
    if (!g) return r;
    r.x = g->bounds.x;
    r.y = (int16_t)(g->bounds.y + g->tab_h);
    r.w = g->bounds.w;
    r.h = (int16_t)(g->bounds.h > g->tab_h ? (g->bounds.h - g->tab_h) : 0);
    return r;
}

int shui_dock_hit_tab(const ShuiDockGroupState *g, int x, int y)
{
    int i;
    if (!g) return -1;
    for (i = 0; i < (int)g->panel_count; ++i) {
        if (shui_rect_contains(shui_dock_tab_rect(g, i), x, y)) {
            return i;
        }
    }
    return -1;
}

int shui_dock_switch_tab(ShuiDockGroupState *g, int tab_idx)
{
    if (!g || tab_idx < 0 || tab_idx >= (int)g->panel_count) return 0;
    g->active_tab = (uint8_t)tab_idx;
    return 1;
}

const ShuiDockPanel *shui_dock_active_panel(
    const ShuiDockGroupState *g,
    const ShuiManifest *m)
{
    uint8_t pidx;
    if (!g || !m || g->panel_count == 0u) return NULL;
    pidx = g->panel_indices[(g->active_tab < g->panel_count) ? g->active_tab : 0u];
    if (pidx >= m->dock_panel_count) return NULL;
    return &m->dock_panels[pidx];
}

#if !defined(SHUI_HOST_TEST)

void shui_dock_draw_chrome_mac(
    const ShuiDockGroupState *g,
    const ShuiManifest *m,
    WindowPtr win)
{
    int i;
    RGBColor tc;
    unsigned long base_rgb = SHUI_COL_PLATINUM;
    if (!g || !m) return;

    if (win) {
        /* Pass inUpdate=false: this runs inside BeginUpdate/EndUpdate, where
           inUpdate=true re-invalidates the window and starves windows behind it. */
        (void)SetThemeWindowBackground(win, 1, false); /* ThemeBrush 1 */
    }
    if (GetThemeBrushAsColor(1, 32, true, &tc) == noErr) {
        base_rgb = ((unsigned long)(tc.red >> 8) << 16) |
                   ((unsigned long)(tc.green >> 8) << 8) |
                   (unsigned long)(tc.blue >> 8);
    }

    TextFont(3);
    TextSize(10);
    TextFace(normal);

    for (i = 0; i < (int)g->panel_count; ++i) {
        ShuiRect tr = shui_dock_tab_rect(g, i);
        uint8_t pidx = g->panel_indices[i];
        int active = (i == (int)g->active_tab);
        shui_bevel(tr.x, tr.y, tr.w, tr.h, active ? SHUI_COL_PAPER : base_rgb, active ? 1 : 0);
        shui_color(SHUI_COL_INK);
        if (pidx < m->dock_panel_count) {
            TextFace(active ? bold : normal);
            shui_draw_label_clipped((short)(tr.x + 6), (short)(tr.y + tr.h - 6),
                                    (short)(tr.w - 12), m->dock_panels[pidx].title);
        }
    }
    TextFace(normal);
    shui_color(SHUI_COL_INK);
}

#endif /* !SHUI_HOST_TEST */

/* ========================================================================= */
/* 3. Thumbnail TreeList                                                     */
/* ========================================================================= */

void shui_tree_init(ShuiTreeState *ts, ShuiRect bounds, int row_height)
{
    if (!ts) return;
    memset(ts, 0, sizeof(*ts));
    ts->bounds = bounds;
    ts->active_index = -1;
    ts->drag_src_index = -1;
    ts->drag_insert_index = -1;
    ts->rename_index = -1;
    if (row_height < 16) row_height = 16;
    if (row_height > 48) row_height = 48;
    ts->row_height = row_height;
    ts->thumb_size = row_height - 4;
    if (ts->thumb_size > (int)SHUI_TREE_THUMB_MAX_DIM) {
        ts->thumb_size = (int)SHUI_TREE_THUMB_MAX_DIM;
    }
    if (ts->thumb_size < 12) ts->thumb_size = 12;
}

int shui_tree_set_node(ShuiTreeState *ts, int index, const ShuiTreeNode *node)
{
    if (!ts || !node || index < 0 || index >= (int)SHUI_TREE_MAX_ITEMS) return 0;
    ts->nodes[index] = *node;
    if (ts->nodes[index].depth >= SHUI_TREE_MAX_DEPTH) {
        ts->nodes[index].depth = (uint8_t)(SHUI_TREE_MAX_DEPTH - 1u);
    }
    if (index + 1 > ts->count) ts->count = index + 1;
    if (node->selected) ts->active_index = index;
    return 1;
}

ShuiRect shui_tree_row_rect(const ShuiTreeState *ts, int row_idx)
{
    ShuiRect r = {0, 0, 0, 0};
    int vis_idx;
    if (!ts || row_idx < 0 || row_idx >= ts->count) return r;
    vis_idx = row_idx - ts->scroll_top;
    if (vis_idx < 0) return r;
    r.x = ts->bounds.x;
    r.y = (int16_t)(ts->bounds.y + vis_idx * ts->row_height);
    r.w = ts->bounds.w;
    r.h = (int16_t)ts->row_height;
    return r;
}

ShuiRect shui_tree_eye_rect(const ShuiTreeState *ts, int row_idx)
{
    ShuiRect rr = shui_tree_row_rect(ts, row_idx);
    ShuiRect er = {0, 0, 0, 0};
    if (rr.w <= 0 || rr.h <= 0) return er;
    er.x = (int16_t)(rr.x + 2);
    er.y = (int16_t)(rr.y + (rr.h - 14) / 2);
    er.w = 16;
    er.h = 14;
    return er;
}

ShuiRect shui_tree_thumb_rect(const ShuiTreeState *ts, int row_idx)
{
    ShuiRect rr = shui_tree_row_rect(ts, row_idx);
    ShuiRect tr = {0, 0, 0, 0};
    int indent = 0;
    int sz;
    if (!ts || rr.w <= 0 || rr.h <= 0) return tr;
    indent = (int)ts->nodes[row_idx].depth * 10;
    sz = ts->thumb_size;
    if (sz > (int)SHUI_TREE_THUMB_MAX_DIM) sz = (int)SHUI_TREE_THUMB_MAX_DIM;
    tr.x = (int16_t)(rr.x + 22 + indent);
    tr.y = (int16_t)(rr.y + (rr.h - sz) / 2);
    tr.w = (int16_t)sz;
    tr.h = (int16_t)sz;
    return tr;
}

ShuiRect shui_tree_badge_rect(const ShuiTreeState *ts, int row_idx)
{
    ShuiRect tr = shui_tree_thumb_rect(ts, row_idx);
    ShuiRect br = {0, 0, 0, 0};
    if (!ts || tr.w <= 0 || !ts->nodes[row_idx].has_mask) return br;
    br.x = (int16_t)(tr.x + tr.w + 4);
    br.y = (int16_t)(tr.y + (tr.h - 14) / 2);
    br.w = 16;
    br.h = 14;
    return br;
}

int shui_tree_hit_test(const ShuiTreeState *ts, int x, int y, int *out_zone)
{
    int i;
    if (out_zone) *out_zone = SHUI_TREE_HIT_NONE;
    if (!ts || !shui_rect_contains(ts->bounds, x, y)) return -1;

    for (i = ts->scroll_top; i < ts->count; ++i) {
        ShuiRect rr = shui_tree_row_rect(ts, i);
        if (rr.y >= ts->bounds.y + ts->bounds.h) break;
        if (!shui_rect_contains(rr, x, y)) continue;
        if (shui_rect_contains(shui_tree_eye_rect(ts, i), x, y)) {
            if (out_zone) *out_zone = SHUI_TREE_HIT_EYE;
        } else if (shui_rect_contains(shui_tree_thumb_rect(ts, i), x, y)) {
            if (out_zone) *out_zone = SHUI_TREE_HIT_THUMB;
        } else if (ts->nodes[i].has_mask &&
                   shui_rect_contains(shui_tree_badge_rect(ts, i), x, y)) {
            if (out_zone) *out_zone = SHUI_TREE_HIT_BADGE;
        } else {
            if (out_zone) *out_zone = SHUI_TREE_HIT_ROW;
        }
        return i;
    }
    return -1;
}

int shui_tree_drag_begin(ShuiTreeState *ts, int x, int y)
{
    int zone = SHUI_TREE_HIT_NONE;
    int idx = shui_tree_hit_test(ts, x, y, &zone);
    if (!ts || idx < 0 || zone == SHUI_TREE_HIT_EYE) return 0;
    ts->dragging = 1;
    ts->drag_src_index = idx;
    ts->drag_insert_index = idx;
    return 1;
}

int shui_tree_drag_update(ShuiTreeState *ts, int x, int y)
{
    int rel_y, slot;
    (void)x;
    if (!ts || !ts->dragging) return -1;
    rel_y = y - (int)ts->bounds.y + ts->scroll_top * ts->row_height;
    if (rel_y < 0) {
        slot = 0;
    } else {
        slot = (rel_y + ts->row_height / 2) / ts->row_height;
    }
    if (slot < 0) slot = 0;
    if (slot > ts->count) slot = ts->count;
    ts->drag_insert_index = slot;
    return slot;
}

int shui_tree_drag_commit(ShuiTreeState *ts, int *out_src, int *out_dst)
{
    int src, ins, dst, i;
    ShuiTreeNode moved;
    if (!ts || !ts->dragging) return 0;
    src = ts->drag_src_index;
    ins = ts->drag_insert_index;
    ts->dragging = 0;
    ts->drag_src_index = -1;
    ts->drag_insert_index = -1;

    if (src < 0 || src >= ts->count || ins < 0 || ins > ts->count) return 0;
    dst = (ins > src) ? (ins - 1) : ins;
    if (dst == src) {
        if (out_src) *out_src = src;
        if (out_dst) *out_dst = dst;
        return 0;
    }

    moved = ts->nodes[src];
    if (dst > src) {
        for (i = src; i < dst; ++i) {
            ts->nodes[i] = ts->nodes[i + 1];
        }
    } else {
        for (i = src; i > dst; --i) {
            ts->nodes[i] = ts->nodes[i - 1];
        }
    }
    ts->nodes[dst] = moved;
    ts->active_index = dst;

    if (out_src) *out_src = src;
    if (out_dst) *out_dst = dst;
    return 1;
}

void shui_tree_drag_cancel(ShuiTreeState *ts)
{
    if (!ts) return;
    ts->dragging = 0;
    ts->drag_src_index = -1;
    ts->drag_insert_index = -1;
}

int shui_tree_rename_begin(ShuiTreeState *ts, int index)
{
    if (!ts || index < 0 || index >= ts->count) return 0;
    ts->renaming = 1;
    ts->rename_index = index;
    snprintf(ts->rename_buf, sizeof(ts->rename_buf), "%s", ts->nodes[index].label);
    return 1;
}

int shui_tree_rename_commit(ShuiTreeState *ts, const char *new_label_utf8)
{
    int idx;
    if (!ts || !ts->renaming) return 0;
    idx = ts->rename_index;
    ts->renaming = 0;
    ts->rename_index = -1;
    if (idx < 0 || idx >= ts->count || !new_label_utf8 || !new_label_utf8[0]) {
        return 0;
    }
    shui_utf8_to_macroman(new_label_utf8, ts->nodes[idx].label, sizeof(ts->nodes[idx].label));
    return 1;
}

void shui_tree_rename_cancel(ShuiTreeState *ts)
{
    if (!ts) return;
    ts->renaming = 0;
    ts->rename_index = -1;
    ts->rename_buf[0] = '\0';
}

#if !defined(SHUI_HOST_TEST)

void shui_tree_blit_thumb_mac(
    ShuiRect dst_slot,
    GWorldPtr src_gw,
    int src_w,
    int src_h)
{
    PixMapHandle pm;
    CGrafPtr saved;
    GDHandle dev;
    RGBColor fgc, bgc;
    Rect src_r, dst_r;

    if (!src_gw || src_w <= 0 || src_h <= 0 || dst_slot.w <= 0 || dst_slot.h <= 0) {
        return;
    }
    pm = GetGWorldPixMap(src_gw);
    if (!pm || !LockPixels(pm)) return;

    SetRect(&src_r, 0, 0, (short)src_w, (short)src_h);
    SetRect(&dst_r, dst_slot.x, dst_slot.y,
            (short)(dst_slot.x + dst_slot.w),
            (short)(dst_slot.y + dst_slot.h));
    GetGWorld(&saved, &dev);
    GetForeColor(&fgc);
    GetBackColor(&bgc);
    /* Always reset ForeColor/BackColor around CopyBits to avoid tinting. */
    ForeColor(blackColor);
    BackColor(whiteColor);
    CopyBits(&((GrafPtr)src_gw)->portBits,
             &((GrafPtr)saved)->portBits,
             &src_r, &dst_r, srcCopy, NULL);
    RGBForeColor(&fgc);
    RGBBackColor(&bgc);
    UnlockPixels(pm);
}

void shui_tree_draw_row_mac(
    const ShuiTreeState *ts,
    int row_idx,
    GWorldPtr thumb_gw,
    int thumb_w,
    int thumb_h)
{
    ShuiRect rr, er, tr, br;
    const ShuiTreeNode *node;
    short text_x;

    if (!ts || row_idx < 0 || row_idx >= ts->count) return;
    rr = shui_tree_row_rect(ts, row_idx);
    if (rr.w <= 0 || rr.h <= 0) return;
    node = &ts->nodes[row_idx];

    shui_bevel(rr.x, rr.y, rr.w, rr.h,
               (row_idx == ts->active_index) ? SHUI_COL_ACTIVE : SHUI_COL_PAPER,
               (row_idx == ts->active_index) ? 1 : 0);
    shui_color(SHUI_COL_INK);

    er = shui_tree_eye_rect(ts, row_idx);
    shui_bevel(er.x, er.y, er.w, er.h, node->visible ? SHUI_COL_ACCENT : SHUI_COL_PLATINUM, 1);
    shui_color(SHUI_COL_INK);

    tr = shui_tree_thumb_rect(ts, row_idx);
    shui_bevel(tr.x, tr.y, tr.w, tr.h, SHUI_COL_PLATINUM, 1);
    shui_color(SHUI_COL_INK);
    if (thumb_gw && thumb_w > 0 && thumb_h > 0) {
        ShuiRect inner = {(int16_t)(tr.x + 1), (int16_t)(tr.y + 1),
                          (int16_t)(tr.w > 2 ? tr.w - 2 : tr.w),
                          (int16_t)(tr.h > 2 ? tr.h - 2 : tr.h)};
        shui_tree_blit_thumb_mac(inner, thumb_gw, thumb_w, thumb_h);
    }

    text_x = (short)(tr.x + tr.w + 6);
    if (node->has_mask) {
        br = shui_tree_badge_rect(ts, row_idx);
        shui_bevel(br.x, br.y, br.w, br.h, SHUI_COL_PAPER, 1);
        shui_color(SHUI_COL_INK);
        text_x = (short)(br.x + br.w + 6);
    }

    TextFont(3);
    TextSize(10);
    TextFace(row_idx == ts->active_index ? bold : normal);
    shui_draw_label_clipped(text_x, (short)(rr.y + (rr.h / 2) + 4),
                            (short)((rr.x + rr.w) - text_x - 6),
                            node->label);
    TextFace(normal);
    shui_color(SHUI_COL_INK);
}

#endif /* !SHUI_HOST_TEST */

/* ========================================================================= */
/* 4. Document Tab Strip (max 4 slots)                                       */
/* ========================================================================= */

void shui_doctabs_init(
    ShuiDocTabStrip *dt,
    ShuiRect bounds,
    int max_slots,
    int show_dirty_dot,
    int show_close_button)
{
    if (!dt) return;
    memset(dt, 0, sizeof(*dt));
    dt->bounds = bounds;
    if (max_slots <= 0) max_slots = (int)SHUI_DOC_TABS_STRIP_MAX;
    if (max_slots > (int)SHUI_DOC_TABS_STRIP_MAX) {
        max_slots = (int)SHUI_DOC_TABS_STRIP_MAX;
    }
    dt->max_slots = max_slots;
    dt->active_slot = -1;
    dt->show_dirty_dot = (uint8_t)(show_dirty_dot ? 1 : 0);
    dt->show_close_button = (uint8_t)(show_close_button ? 1 : 0);
}

int shui_doctabs_count(const ShuiDocTabStrip *dt)
{
    int i, n = 0;
    if (!dt) return 0;
    for (i = 0; i < dt->max_slots; ++i) {
        if (dt->slots[i].occupied) n++;
    }
    return n;
}

int shui_doctabs_open(
    ShuiDocTabStrip *dt,
    uint32_t doc_handle,
    const char *title_utf8,
    int dirty)
{
    int i;
    if (!dt) return -1;
    for (i = 0; i < dt->max_slots; ++i) {
        if (!dt->slots[i].occupied) {
            dt->slots[i].occupied = 1u;
            dt->slots[i].doc_handle = doc_handle;
            dt->slots[i].dirty = (uint8_t)(dirty ? 1 : 0);
            shui_utf8_to_macroman(title_utf8 ? title_utf8 : "Untitled",
                                  dt->slots[i].title,
                                  sizeof(dt->slots[i].title));
            dt->active_slot = i;
            return i;
        }
    }
    return -1;
}

int shui_doctabs_close(ShuiDocTabStrip *dt, int slot)
{
    int i;
    if (!dt || slot < 0 || slot >= dt->max_slots || !dt->slots[slot].occupied) {
        return 0;
    }
    memset(&dt->slots[slot], 0, sizeof(dt->slots[slot]));
    if (dt->active_slot == slot) {
        dt->active_slot = -1;
        for (i = 0; i < dt->max_slots; ++i) {
            if (dt->slots[i].occupied) {
                dt->active_slot = i;
                break;
            }
        }
    }
    return 1;
}

int shui_doctabs_set_dirty(ShuiDocTabStrip *dt, int slot, int dirty)
{
    if (!dt || slot < 0 || slot >= dt->max_slots || !dt->slots[slot].occupied) {
        return 0;
    }
    dt->slots[slot].dirty = (uint8_t)(dirty ? 1 : 0);
    return 1;
}

int shui_doctabs_switch(ShuiDocTabStrip *dt, int slot)
{
    if (!dt || slot < 0 || slot >= dt->max_slots || !dt->slots[slot].occupied) {
        return 0;
    }
    dt->active_slot = slot;
    return 1;
}

ShuiRect shui_doctabs_tab_rect(const ShuiDocTabStrip *dt, int slot)
{
    ShuiRect r = {0, 0, 0, 0};
    int tw;
    if (!dt || slot < 0 || slot >= dt->max_slots || dt->max_slots <= 0) return r;
    tw = dt->bounds.w / dt->max_slots;
    r.x = (int16_t)(dt->bounds.x + slot * tw);
    r.y = dt->bounds.y;
    r.w = (int16_t)((slot + 1 == dt->max_slots)
                        ? (dt->bounds.w - slot * tw)
                        : tw);
    r.h = dt->bounds.h;
    return r;
}

ShuiRect shui_doctabs_dirty_rect(const ShuiDocTabStrip *dt, int slot)
{
    ShuiRect tr = shui_doctabs_tab_rect(dt, slot);
    ShuiRect dr = {0, 0, 0, 0};
    if (!dt || !dt->show_dirty_dot || tr.w <= 0 || !dt->slots[slot].dirty) return dr;
    dr.x = (int16_t)(tr.x + 6);
    dr.y = (int16_t)(tr.y + (tr.h - 6) / 2);
    dr.w = 6;
    dr.h = 6;
    return dr;
}

ShuiRect shui_doctabs_close_rect(const ShuiDocTabStrip *dt, int slot)
{
    ShuiRect tr = shui_doctabs_tab_rect(dt, slot);
    ShuiRect cr = {0, 0, 0, 0};
    if (!dt || !dt->show_close_button || tr.w < 24 || !dt->slots[slot].occupied) {
        return cr;
    }
    cr.x = (int16_t)(tr.x + tr.w - 16);
    cr.y = (int16_t)(tr.y + (tr.h - 12) / 2);
    cr.w = 12;
    cr.h = 12;
    return cr;
}

int shui_doctabs_hit_test(const ShuiDocTabStrip *dt, int x, int y, int *out_zone)
{
    int i;
    if (out_zone) *out_zone = SHUI_DOCTAB_HIT_NONE;
    if (!dt || !shui_rect_contains(dt->bounds, x, y)) return -1;

    for (i = 0; i < dt->max_slots; ++i) {
        ShuiRect tr;
        if (!dt->slots[i].occupied) continue;
        tr = shui_doctabs_tab_rect(dt, i);
        if (!shui_rect_contains(tr, x, y)) continue;
        if (dt->show_close_button &&
            shui_rect_contains(shui_doctabs_close_rect(dt, i), x, y)) {
            if (out_zone) *out_zone = SHUI_DOCTAB_HIT_CLOSE;
        } else {
            if (out_zone) *out_zone = SHUI_DOCTAB_HIT_TAB;
        }
        return i;
    }
    return -1;
}

#if !defined(SHUI_HOST_TEST)

void shui_doctabs_draw_mac(const ShuiDocTabStrip *dt)
{
    int i;
    if (!dt) return;
    shui_box_fill(dt->bounds.x, dt->bounds.y, dt->bounds.w, dt->bounds.h, SHUI_COL_PLATINUM);
    TextFont(3);
    TextSize(10);

    for (i = 0; i < dt->max_slots; ++i) {
        ShuiRect tr, dr, cr;
        int active;
        short tx;
        if (!dt->slots[i].occupied) continue;
        tr = shui_doctabs_tab_rect(dt, i);
        active = (i == dt->active_slot);
        shui_bevel(tr.x, tr.y, tr.w, tr.h, active ? SHUI_COL_PAPER : SHUI_COL_PLATINUM, active ? 1 : 0);
        shui_color(SHUI_COL_INK);

        tx = (short)(tr.x + 6);
        if (dt->show_dirty_dot && dt->slots[i].dirty) {
            dr = shui_doctabs_dirty_rect(dt, i);
            shui_box_fill(dr.x, dr.y, dr.w, dr.h, SHUI_COL_DIRTY);
            shui_color(SHUI_COL_INK);
            tx = (short)(dr.x + dr.w + 4);
        }
        if (dt->show_close_button) {
            cr = shui_doctabs_close_rect(dt, i);
            shui_bevel(cr.x, cr.y, cr.w, cr.h, SHUI_COL_PLATINUM, 0);
            shui_color(SHUI_COL_INK);
            MoveTo((short)(cr.x + 3), (short)(cr.y + 9));
            DrawText((Ptr)"x", 0, 1);
        }

        TextFace(active ? bold : normal);
        shui_draw_label_clipped(tx, (short)(tr.y + (tr.h / 2) + 4),
                                (short)(tr.w - (tx - tr.x) - (dt->show_close_button ? 20 : 6)),
                                dt->slots[i].title);
    }
    TextFace(normal);
    shui_color(SHUI_COL_INK);
}

#endif /* !SHUI_HOST_TEST */

/* ========================================================================= */
/* 5. Contextual Task Bar                                                    */
/* ========================================================================= */

int shui_taskbar_eval_context(
    const char *context_when,
    const ShuiTaskBarContext *ctx)
{
    if (!context_when || !context_when[0]) return 0;
    if (strcmp(context_when, "always") == 0) return 1;
    if (!ctx) return 0;
    if (strcmp(context_when, "has_selection") == 0) return ctx->has_selection ? 1 : 0;
    if (strcmp(context_when, "has_active_layer") == 0) return ctx->has_active_layer ? 1 : 0;
    if (strcmp(context_when, "has_vector_path") == 0) return ctx->has_vector_path ? 1 : 0;
    if (strcmp(context_when, "has_transform") == 0) return ctx->has_transform ? 1 : 0;
    if (strcmp(context_when, "has_text_focus") == 0) return ctx->has_text_focus ? 1 : 0;
    if (strncmp(context_when, "custom:", 7) == 0) {
        const char *key = context_when + 7;
        int i;
        for (i = 0; i < ctx->custom_count && i < (int)SHUI_MAX_TASKBAR_CUSTOM; ++i) {
            if (strcmp(ctx->custom[i].key, key) == 0) {
                return ctx->custom[i].value ? 1 : 0;
            }
        }
        return 0;
    }
    return 0;
}

int shui_taskbar_find_visible(
    const ShuiManifest *m,
    const ShuiTaskBarContext *ctx,
    int *out_group_indices,
    int max_out)
{
    uint16_t i;
    int found = 0;
    if (!m || !out_group_indices || max_out <= 0) return 0;
    for (i = 0; i < m->taskbar_group_count && found < max_out; ++i) {
        if (shui_taskbar_eval_context(m->taskbar_groups[i].context_when, ctx)) {
            out_group_indices[found++] = (int)i;
        }
    }
    return found;
}

ShuiRect shui_taskbar_item_rect(
    ShuiRect bar_bounds,
    int item_idx,
    int item_count)
{
    ShuiRect r = {0, 0, 0, 0};
    int gap = 4;
    int avail_w, bw;
    if (item_count <= 0 || item_idx < 0 || item_idx >= item_count) return r;
    avail_w = bar_bounds.w - gap * (item_count + 1);
    if (avail_w <= 0) return r;
    bw = avail_w / item_count;
    r.x = (int16_t)(bar_bounds.x + gap + item_idx * (bw + gap));
    r.y = (int16_t)(bar_bounds.y + 3);
    r.w = (int16_t)bw;
    r.h = (int16_t)(bar_bounds.h > 6 ? bar_bounds.h - 6 : bar_bounds.h);
    return r;
}

int shui_taskbar_hit_test(
    const ShuiManifest *m,
    const ShuiTaskBarContext *ctx,
    ShuiRect bar_bounds,
    int x,
    int y,
    uint32_t *out_cmd)
{
    int vis[SHUI_MAX_TASKBAR_GROUPS];
    int vis_n, total_items = 0, gi, flat = 0;
    uint16_t j;

    if (out_cmd) *out_cmd = 0u;
    if (!m || !shui_rect_contains(bar_bounds, x, y)) return -1;
    vis_n = shui_taskbar_find_visible(m, ctx, vis, (int)SHUI_MAX_TASKBAR_GROUPS);
    if (vis_n <= 0) return -1;

    for (gi = 0; gi < vis_n; ++gi) {
        total_items += (int)m->taskbar_groups[vis[gi]].item_count;
    }
    if (total_items <= 0) return -1;

    for (gi = 0; gi < vis_n; ++gi) {
        const ShuiTaskBarGroup *g = &m->taskbar_groups[vis[gi]];
        for (j = 0; j < g->item_count; ++j) {
            ShuiRect ir;
            if ((uint32_t)g->item_start + j >= m->taskbar_item_count) break;
            ir = shui_taskbar_item_rect(bar_bounds, flat, total_items);
            if (shui_rect_contains(ir, x, y)) {
                if (out_cmd) *out_cmd = m->taskbar_items[g->item_start + j].cmd;
                return flat;
            }
            flat++;
        }
    }
    return -1;
}

#if !defined(SHUI_HOST_TEST)

void shui_taskbar_draw_mac(
    const ShuiManifest *m,
    const ShuiTaskBarContext *ctx,
    ShuiRect bar_bounds,
    const ShuiBitmask *enable_bits)
{
    int vis[SHUI_MAX_TASKBAR_GROUPS];
    int vis_n, total_items = 0, gi, flat = 0;
    uint16_t j;

    if (!m) return;
    vis_n = shui_taskbar_find_visible(m, ctx, vis, (int)SHUI_MAX_TASKBAR_GROUPS);
    if (vis_n <= 0) return;

    shui_bevel(bar_bounds.x, bar_bounds.y, bar_bounds.w, bar_bounds.h, SHUI_COL_PLATINUM, 0);
    shui_color(SHUI_COL_INK);

    for (gi = 0; gi < vis_n; ++gi) {
        total_items += (int)m->taskbar_groups[vis[gi]].item_count;
    }
    TextFont(3);
    TextSize(10);
    TextFace(normal);

    for (gi = 0; gi < vis_n; ++gi) {
        const ShuiTaskBarGroup *g = &m->taskbar_groups[vis[gi]];
        for (j = 0; j < g->item_count; ++j) {
            const ShuiTaskBarItem *it;
            ShuiRect ir;
            int enabled;
            if ((uint32_t)g->item_start + j >= m->taskbar_item_count) break;
            it = &m->taskbar_items[g->item_start + j];
            ir = shui_taskbar_item_rect(bar_bounds, flat, total_items);
            enabled = (it->enable_bit >= 0)
                          ? shui_bitmask_get(enable_bits, (uint16_t)it->enable_bit)
                          : 1;
            shui_bevel(ir.x, ir.y, ir.w, ir.h,
                       enabled ? SHUI_COL_PAPER : SHUI_COL_PLATINUM, 1);
            shui_color(enabled ? SHUI_COL_INK : SHUI_COL_SHADE);
            shui_draw_label_clipped((short)(ir.x + 6), (short)(ir.y + (ir.h / 2) + 4),
                                    (short)(ir.w - 12), it->label);
            flat++;
        }
    }
    shui_color(SHUI_COL_INK);
}

#endif /* !SHUI_HOST_TEST */

/* ========================================================================= */
/* 6. Action/Macro List Widget                                               */
/* ========================================================================= */

#define SHUI_ACTION_BAR_H 22
#define SHUI_ACTION_ROW_H 16

void shui_action_list_init(ShuiActionListState *st)
{
    if (!st) return;
    memset(st, 0, sizeof(*st));
    st->selected_idx = -1;
}

void shui_action_list_clear(ShuiActionListState *st)
{
    if (!st) return;
    st->recording = 0u;
    st->step_count = 0;
    st->selected_idx = -1;
    st->scroll_idx = 0;
    memset(st->labels, 0, sizeof(st->labels));
}

int shui_action_list_add_step(ShuiActionListState *st, const char *label)
{
    int idx;
    if (!st || st->step_count < 0 || st->step_count >= (int)SHUI_ACTION_MAX_STEPS) {
        return -1;
    }
    idx = st->step_count;
    shui_utf8_to_macroman(
        label ? label : "",
        st->labels[idx],
        SHUI_ACTION_LABEL_MAX);
    st->step_count = idx + 1;
    st->selected_idx = idx;
    return idx;
}

int shui_action_list_set_steps(
    ShuiActionListState *st,
    const char *const *labels,
    int count)
{
    int i, n;
    if (!st || count < 0 || (!labels && count > 0)) return -1;
    n = count;
    if (n > (int)SHUI_ACTION_MAX_STEPS) n = (int)SHUI_ACTION_MAX_STEPS;
    for (i = 0; i < n; ++i) {
        shui_utf8_to_macroman(
            labels[i] ? labels[i] : "",
            st->labels[i],
            SHUI_ACTION_LABEL_MAX);
    }
    for (i = n; i < (int)SHUI_ACTION_MAX_STEPS; ++i) {
        st->labels[i][0] = '\0';
    }
    st->step_count = n;
    if (n == 0) {
        st->selected_idx = -1;
        st->scroll_idx = 0;
    } else {
        if (st->selected_idx >= n) st->selected_idx = n - 1;
        if (st->scroll_idx < 0) st->scroll_idx = 0;
        if (st->scroll_idx >= n) st->scroll_idx = n - 1;
    }
    return n;
}

ShuiRect shui_action_list_list_rect(int x, int y, int w, int h)
{
    ShuiRect r = {0, 0, 0, 0};
    int list_h;
    if (w <= 4 || h <= SHUI_ACTION_BAR_H + 4) return r;
    list_h = h - SHUI_ACTION_BAR_H - 4;
    r.x = (int16_t)(x + 2);
    r.y = (int16_t)(y + 2);
    r.w = (int16_t)(w - 4);
    r.h = (int16_t)list_h;
    return r;
}

ShuiRect shui_action_list_btn_rect(int x, int y, int w, int h, int btn_idx)
{
    ShuiRect r = {0, 0, 0, 0};
    int pad = 2;
    int gap = 2;
    int avail_w, bw, bx;
    if (w <= 0 || h < SHUI_ACTION_BAR_H) return r;
    if (btn_idx < 0 || btn_idx >= SHUI_ACT_BTN_COUNT) return r;
    avail_w = w - pad * 2 - gap * (SHUI_ACT_BTN_COUNT - 1);
    if (avail_w < SHUI_ACT_BTN_COUNT) return r;
    bw = avail_w / SHUI_ACT_BTN_COUNT;
    bx = x + pad + btn_idx * (bw + gap);
    r.x = (int16_t)bx;
    r.y = (int16_t)(y + h - SHUI_ACTION_BAR_H + 2);
    r.w = (int16_t)((btn_idx == SHUI_ACT_BTN_COUNT - 1)
                        ? (x + w - pad - bx)
                        : bw);
    r.h = (int16_t)(SHUI_ACTION_BAR_H - 4);
    return r;
}

int shui_action_list_hit_btn(int x, int y, int w, int h, int mx, int my)
{
    int i;
    for (i = 0; i < SHUI_ACT_BTN_COUNT; ++i) {
        if (shui_rect_contains(shui_action_list_btn_rect(x, y, w, h, i), mx, my)) {
            return i;
        }
    }
    return -1;
}

int shui_action_list_hit_row(
    const ShuiActionListState *st,
    int x,
    int y,
    int w,
    int h,
    int mx,
    int my)
{
    ShuiRect lr;
    int scroll, vis_row, idx, count;
    if (!st || st->step_count <= 0) return -1;
    lr = shui_action_list_list_rect(x, y, w, h);
    if (lr.w <= 0 || lr.h <= 0 || !shui_rect_contains(lr, mx, my)) return -1;

    count = st->step_count;
    if (count > (int)SHUI_ACTION_MAX_STEPS) count = (int)SHUI_ACTION_MAX_STEPS;
    scroll = st->scroll_idx;
    if (scroll < 0) scroll = 0;
    if (scroll >= count) return -1;
    vis_row = (my - (int)lr.y) / SHUI_ACTION_ROW_H;
    idx = scroll + vis_row;
    if (idx < 0 || idx >= count) return -1;
    return idx;
}

#if !defined(SHUI_HOST_TEST)

void shui_action_list_draw_mac(
    const ShuiActionListState *st,
    int x,
    int y,
    int w,
    int h)
{
    static const char *const k_btn_labels[SHUI_ACT_BTN_COUNT] = {
        "Rec", "Stop", "Play", "Del", "Clr"
    };
    ShuiRect lr;
    int count, scroll, row, i;

    if (!st || w <= 0 || h <= 0) return;
    shui_bevel((short)x, (short)y, (short)w, (short)h, SHUI_COL_PLATINUM, 0);
    shui_color(SHUI_COL_INK);

    TextFont(3);
    TextSize(9);
    TextFace(normal);

    lr = shui_action_list_list_rect(x, y, w, h);
    if (lr.w > 0 && lr.h > 0) {
        shui_bevel(lr.x, lr.y, lr.w, lr.h, SHUI_COL_PAPER, 1);
        shui_color(SHUI_COL_INK);

        count = st->step_count;
        if (count < 0) count = 0;
        if (count > (int)SHUI_ACTION_MAX_STEPS) count = (int)SHUI_ACTION_MAX_STEPS;
        scroll = st->scroll_idx;
        if (scroll < 0) scroll = 0;

        for (row = 0; ; ++row) {
            int idx = scroll + row;
            short ry = (short)(lr.y + 1 + row * SHUI_ACTION_ROW_H);
            short rh = (short)(SHUI_ACTION_ROW_H);
            char line[64];
            if (idx >= count || ry + rh > lr.y + lr.h) break;
            if (idx == st->selected_idx) {
                shui_box_fill((short)(lr.x + 1), ry, (short)(lr.w - 2), rh, SHUI_COL_ACTIVE);
            }
            shui_color(SHUI_COL_INK);
            TextFace(idx == st->selected_idx ? bold : normal);
            snprintf(line, sizeof(line), "%d. %.*s",
                     idx + 1, (int)(SHUI_ACTION_LABEL_MAX - 1u), st->labels[idx]);
            shui_draw_label_clipped((short)(lr.x + 4), (short)(ry + 11),
                                    (short)(lr.w - 8), line);
        }
        TextFace(normal);
    }

    for (i = 0; i < SHUI_ACT_BTN_COUNT; ++i) {
        ShuiRect br = shui_action_list_btn_rect(x, y, w, h, i);
        int is_rec_on = (i == SHUI_ACT_BTN_REC && st->recording != 0u);
        short tx;
        if (br.w <= 0 || br.h <= 0) continue;
        shui_bevel(br.x, br.y, br.w, br.h,
                   is_rec_on ? SHUI_COL_ACTIVE : SHUI_COL_PLATINUM,
                   is_rec_on ? 1 : 0);
        shui_color(SHUI_COL_INK);

        tx = (short)(br.x + 4);
        if (is_rec_on && br.w >= 14) {
            Rect dot;
            SetRect(&dot,
                    (short)(br.x + 4),
                    (short)(br.y + (br.h - 6) / 2),
                    (short)(br.x + 10),
                    (short)(br.y + (br.h + 6) / 2));
            shui_color(SHUI_COL_REC);
            PaintOval(&dot);
            shui_color(SHUI_COL_INK);
            tx = (short)(br.x + 12);
        }
        shui_draw_label_clipped(tx, (short)(br.y + br.h - 5),
                                (short)(br.x + br.w - tx - 2),
                                k_btn_labels[i]);
    }
    shui_color(SHUI_COL_INK);
}

#endif /* !SHUI_HOST_TEST */
