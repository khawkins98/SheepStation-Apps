#include "sp_menus.h"

#include <stdio.h>
#include <string.h>

#if !defined(SP_HOST_TEST)
#include <Multiverse.h>
#include "LabKit.h"
#include "LabSave.h"
#endif

static const char *const kBlendLabels[SP_BLEND_MODE_COUNT] = {
    "Normal", "Dissolve",
    "Darken", "Multiply", "Color Burn", "Linear Burn", "Darker Color",
    "Lighten", "Screen", "Color Dodge", "Linear Dodge", "Lighter Color",
    "Overlay", "Soft Light", "Hard Light", "Vivid Light", "Linear Light",
    "Pin Light", "Hard Mix",
    "Difference", "Exclusion", "Subtract", "Divide",
    "Hue", "Saturation", "Color", "Luminosity",
    "Pass Through",
    /* Paint.NET extended modes (indices 28..33 -> placed in More Blend Modes submenu). */
    "Reflect", "Glow", "Negation", "Xor", "Color Burn (PDN)", "Color Dodge (PDN)"
};

static const char *const kBlendKeys[SP_BLEND_MODE_COUNT] = {
    "Normal", "Dissolve",
    "Darken", "Multiply", "ColorBurn", "LinearBurn", "DarkerColor",
    "Lighten", "Screen", "ColorDodge", "LinearDodge", "LighterColor",
    "Overlay", "SoftLight", "HardLight", "VividLight", "LinearLight",
    "PinLight", "HardMix",
    "Difference", "Exclusion", "Subtract", "Divide",
    "Hue", "Saturation", "Color", "Luminosity",
    "PassThrough",
    "Reflect", "Glow", "Negation", "Xor", "PaintNetColorBurn", "PaintNetColorDodge"
};

static const int kZoomPresets[SP_ZOOM_PRESET_COUNT] = {
    25, 33, 50, 67, 100, 150, 200, 300, 400, 800
};

const char *sp_blend_mode_label(uint32_t idx)
{
    return (idx < SP_BLEND_MODE_COUNT) ? kBlendLabels[idx] : "Normal";
}

const char *sp_blend_mode_key(uint32_t idx)
{
    return (idx < SP_BLEND_MODE_COUNT) ? kBlendKeys[idx] : "Normal";
}

int sp_zoom_preset_pct(uint32_t idx)
{
    return (idx < SP_ZOOM_PRESET_COUNT) ? kZoomPresets[idx] : 100;
}

static SpMenuDef *add_menu(SpMenuModel *model, int id, const char *title, int is_sub)
{
    SpMenuDef *m;
    if (!model || model->menu_count >= SP_MENU_MAX_MENUS) return NULL;
    m = &model->menus[model->menu_count++];
    memset(m, 0, sizeof(*m));
    m->menu_id = id;
    m->is_submenu = is_sub;
    snprintf(m->title, sizeof(m->title), "%s", title ? title : "");
    return m;
}

static int add_item(SpMenuDef *m, const char *label, char key, int cmd_id)
{
    SpMenuItemDef *it;
    if (!m || m->item_count >= SP_MENU_MAX_ITEMS) return 0;
    it = &m->items[m->item_count++];
    snprintf(it->label, sizeof(it->label), "%s", label ? label : "");
    it->key = key;
    it->cmd_id = cmd_id;
    it->submenu_id = 0;
    return 1;
}

static int add_sep(SpMenuDef *m)
{
    return add_item(m, "-", 0, 0);
}

static int add_sub_item(SpMenuDef *m, const char *label, int sub_id)
{
    SpMenuItemDef *it;
    if (!m || m->item_count >= SP_MENU_MAX_ITEMS) return 0;
    it = &m->items[m->item_count++];
    snprintf(it->label, sizeof(it->label), "%s", label ? label : "");
    it->key = 0;
    it->cmd_id = 0;
    it->submenu_id = sub_id;
    return 1;
}

static int group_matches_gallery(const char *grp, int bucket)
{
    /* bucket 0: Artistic (15)
       bucket 1: Brush Strokes (8) + Sketch (14) = 22
       bucket 2: Distort (3) + Stylize (1) + Texture (6) = 10 */
    if (!grp) return 0;
    if (bucket == 0) return strcmp(grp, "Artistic") == 0;
    if (bucket == 1) return (strcmp(grp, "Brush Strokes") == 0 || strcmp(grp, "Sketch") == 0);
    return (strcmp(grp, "Distort") == 0 || strcmp(grp, "Stylize") == 0 || strcmp(grp, "Texture") == 0);
}

int sp_menus_build_model(SpMenuModel *model, const SpSchemaCatalog *cat,
                         const SpAppState *st)
{
    return sp_menus_build_model_ex(model, cat, st, NULL, NULL, 0u, -1);
}

int sp_menus_build_model_ex(SpMenuModel *model, const SpSchemaCatalog *cat,
                            const SpAppState *st,
                            const char *const *doc_titles,
                            const int *doc_slot_ids,
                            uint32_t doc_count,
                            int active_doc_slot)
{
    SpMenuDef *m;
    SpMenuDef *sub;
    uint32_t i;
    int next_filt_id = SP_MID_SUB_FILT_BASE;
    (void)active_doc_slot;

    if (!model) return 0;
    memset(model, 0, sizeof(*model));

    /* Apple menu (128) - About placeholder (mac side appends DRVR desk accessories). */
    m = add_menu(model, SP_MID_APPLE, "\024", 0);
    add_item(m, "About SheepPhoto...", 0, SP_CMD_ABOUT);

    /* File menu (129) */
    m = add_menu(model, SP_MID_FILE, "File", 0);
    add_item(m, "New...", 'N', SP_CMD_NEW_DOC);
    add_item(m, "New Sample", 0, SP_CMD_NEW_SAMPLE);
    add_item(m, "Open / Import...", 'O', SP_CMD_OPEN);
    add_item(m, "Close", 'W', SP_CMD_CLOSE_DOC);
    add_sep(m);
    add_item(m, "Save Copy (.pcraft)...", 'S', SP_CMD_SAVE_COPY);
    add_item(m, "Export...", 0, SP_CMD_EXPORT_STUDIO);
    add_sub_item(m, "Export", SP_MID_SUB_EXPORT);
    add_sep(m);
    add_item(m, "Recover Pending Save...", 0, SP_CMD_RECOVER);
    add_item(m, "Reconnect Engine", 0, SP_CMD_RECONNECT);
    add_item(m, "Cancel Operation", '.', SP_CMD_CANCEL);
    add_sep(m);
    add_item(m, "Quit", 'Q', SP_CMD_QUIT);

    /* File > Export submenu (140) */
    sub = add_menu(model, SP_MID_SUB_EXPORT, "Export", 1);
    add_item(sub, "PNG...", 0, SP_CMD_EXPORT_PNG);
    add_item(sub, "JPEG...", 0, SP_CMD_EXPORT_JPEG);
    add_item(sub, "TIFF...", 0, SP_CMD_EXPORT_TIFF);
    add_item(sub, "WebP...", 0, SP_CMD_EXPORT_WEBP);
    add_item(sub, "PSD / PSB...", 0, SP_CMD_EXPORT_PSD);

    /* Edit menu (130): Undo/Redo, clipboard/transform, Tools submenu (18 items <= 31). */
    m = add_menu(model, SP_MID_EDIT, "Edit", 0);
    add_item(m, "Undo", 'Z', SP_CMD_UNDO);
    add_item(m, "Redo", 'Y', SP_CMD_REDO);
    add_sep(m);
    add_item(m, "Cut", 'X', SP_CMD_EDIT_CUT);
    add_item(m, "Copy", 'C', SP_CMD_EDIT_COPY);
    add_item(m, "Copy Merged", 0, SP_CMD_EDIT_COPY_MERGED);
    add_item(m, "Paste", 'V', SP_CMD_EDIT_PASTE);
    add_item(m, "Clear", 0, SP_CMD_EDIT_CLEAR);
    add_sep(m);
    add_item(m, "Fill...", 0, SP_CMD_EDIT_FILL);
    add_item(m, "Stroke...", 0, SP_CMD_EDIT_STROKE);
    add_item(m, "Free Transform", 'T', SP_CMD_EDIT_FREE_TRANSFORM);
    add_sep(m);
    add_sub_item(m, "Tools", SP_MID_SUB_TOOLS);
    add_item(m, "Smaller Brush", '[', SP_CMD_BRUSH_SMALLER);
    add_item(m, "Larger Brush", ']', SP_CMD_BRUSH_LARGER);
    add_item(m, "Swap FG/BG Colors", 0, SP_CMD_SWAP_COLORS);
    add_item(m, "Reset Colors (B/W)", 0, SP_CMD_RESET_COLORS);

    /* Edit > Tools (151): 14 Tier A tools + More Tools submenu (15 <= 31). */
    sub = add_menu(model, SP_MID_SUB_TOOLS, "Tools", 1);
    add_item(sub, "Move", 0, SP_CMD_TOOL_MOVE);
    add_item(sub, "Rect Marquee", 0, SP_CMD_TOOL_MARQUEE_RECT);
    add_item(sub, "Ellipse Marquee", 0, SP_CMD_TOOL_MARQUEE_ELL);
    add_item(sub, "Lasso", 0, SP_CMD_TOOL_LASSO);
    add_item(sub, "Magic Wand", 0, SP_CMD_TOOL_MAGIC_WAND);
    add_item(sub, "Crop", 0, SP_CMD_TOOL_CROP);
    add_item(sub, "Brush", 'B', SP_CMD_TOOL_BRUSH);
    add_item(sub, "Eraser", 'E', SP_CMD_TOOL_ERASER);
    add_item(sub, "Paint Bucket", 'G', SP_CMD_TOOL_BUCKET);
    add_item(sub, "Gradient", 0, SP_CMD_TOOL_GRADIENT);
    add_item(sub, "Eyedropper", 'I', SP_CMD_TOOL_EYEDROPPER);
    add_item(sub, "Type", 0, SP_CMD_TOOL_TYPE);
    add_item(sub, "Hand", 'H', SP_CMD_TOOL_HAND);
    add_item(sub, "Zoom", 0, SP_CMD_TOOL_ZOOM);
    add_sub_item(sub, "More Tools", SP_MID_SUB_TOOLS_MORE);

    /* Edit > Tools > More Tools (152): 21 Tier B tools (21 <= 31). */
    sub = add_menu(model, SP_MID_SUB_TOOLS_MORE, "More Tools", 1);
    add_item(sub, "Pencil", 0, SP_CMD_TOOL_PENCIL);
    add_item(sub, "Clone Stamp", 0, SP_CMD_TOOL_CLONE_STAMP);
    add_item(sub, "Spot Healing", 0, SP_CMD_TOOL_SPOT_HEALING);
    add_item(sub, "Healing", 0, SP_CMD_TOOL_HEALING);
    add_item(sub, "Dodge", 0, SP_CMD_TOOL_DODGE);
    add_item(sub, "Burn", 0, SP_CMD_TOOL_BURN);
    add_item(sub, "Sponge", 0, SP_CMD_TOOL_SPONGE);
    add_item(sub, "Blur Brush", 0, SP_CMD_TOOL_BLUR_BRUSH);
    add_item(sub, "Sharpen Brush", 0, SP_CMD_TOOL_SHARPEN_BRUSH);
    add_item(sub, "Smudge", 0, SP_CMD_TOOL_SMUDGE);
    add_item(sub, "Background Eraser", 0, SP_CMD_TOOL_BG_ERASER);
    add_item(sub, "Magic Eraser", 0, SP_CMD_TOOL_MAGIC_ERASER);
    add_item(sub, "Color Replacement", 0, SP_CMD_TOOL_COLOR_REPLACE);
    add_item(sub, "Polygon Lasso", 0, SP_CMD_TOOL_POLYGON_LASSO);
    add_item(sub, "Quick Selection", 0, SP_CMD_TOOL_QUICK_SELECT);
    add_item(sub, "Pen", 0, SP_CMD_TOOL_PEN);
    add_item(sub, "Path Selection", 0, SP_CMD_TOOL_PATH_SELECT);
    add_item(sub, "Rect Shape", 0, SP_CMD_TOOL_SHAPE_RECT);
    add_item(sub, "Ellipse Shape", 0, SP_CMD_TOOL_SHAPE_ELLIPSE);
    add_item(sub, "Polygon Shape", 0, SP_CMD_TOOL_SHAPE_POLYGON);
    add_item(sub, "Line Shape", 0, SP_CMD_TOOL_SHAPE_LINE);

    /* Image menu (131) */
    m = add_menu(model, SP_MID_IMAGE, "Image", 0);
    add_sub_item(m, "Adjustments", SP_MID_SUB_ADJUST);
    add_sub_item(m, "Rotate/Flip", SP_MID_SUB_ROTATE);
    add_sep(m);
    add_item(m, "Image Size...", 0, SP_CMD_DOC_RESIZE);
    add_item(m, "Canvas Size...", 0, SP_CMD_DOC_CANVAS_SIZE);
    add_item(m, "Crop", 0, SP_CMD_DOC_CROP);
    add_sep(m);
    add_item(m, "Histogram", 0, SP_CMD_DOC_HISTOGRAM);

    /* Image > Adjustments (141) auto-populated from OP_SCHEMA adjustment category */
    sub = add_menu(model, SP_MID_SUB_ADJUST, "Adjustments", 1);
    if (cat && cat->cmd_count > 0) {
        for (i = 0; i < cat->cmd_count && sub->item_count < SP_MENU_MAX_ITEMS; ++i) {
            if (cat->cmds[i].category == SP_CAT_ADJUSTMENT) {
                add_item(sub, cat->cmds[i].label, 0, SP_CMD_SCHEMA_BASE + (int)i);
            }
        }
    }
    if (sub->item_count == 0) {
        add_item(sub, "(Connect Engine)", 0, 0);
    }

    /* Image > Rotate/Flip (142) */
    sub = add_menu(model, SP_MID_SUB_ROTATE, "Rotate/Flip", 1);
    add_item(sub, "90 Clockwise", 0, SP_CMD_DOC_ROTATE_90CW);
    add_item(sub, "90 Counter Clockwise", 0, SP_CMD_DOC_ROTATE_90CCW);
    add_item(sub, "180 Degrees", 0, SP_CMD_DOC_ROTATE_180);
    add_sep(sub);
    add_item(sub, "Flip Horizontal", 0, SP_CMD_DOC_FLIP_H);
    add_item(sub, "Flip Vertical", 0, SP_CMD_DOC_FLIP_V);

    /* Layer menu (132): 20 items <= 31 */
    m = add_menu(model, SP_MID_LAYER, "Layer", 0);
    add_item(m, "New Layer", 0, SP_CMD_LAYER_NEW);
    add_item(m, "New Group", 0, SP_CMD_LAYER_NEW_GROUP);
    add_sub_item(m, "New Adjustment Layer", SP_MID_SUB_LAYER_ADJ);
    add_item(m, "Duplicate Layer", 0, SP_CMD_LAYER_DUPLICATE);
    add_item(m, "Delete Layer", 0, SP_CMD_LAYER_DELETE);
    add_item(m, "Rename Layer...", 0, SP_CMD_LAYER_RENAME);
    add_item(m, "Edit Text...", 0, SP_CMD_LAYER_EDIT_TEXT);
    add_sep(m);
    add_item(m, "Layer Styles...", 0, SP_CMD_LAYER_STYLES);
    add_item(m, "Rasterize Layer", 0, SP_CMD_LAYER_RASTERIZE);
    add_sep(m);
    add_item(m, "Toggle Visibility", 0, SP_CMD_LAYER_TOGGLE_VIS);
    add_sub_item(m, "Blend Mode", SP_MID_SUB_BLEND);
    add_sub_item(m, "Opacity", SP_MID_SUB_OPACITY);
    add_sub_item(m, "Layer Mask", SP_MID_SUB_MASK);
    add_sub_item(m, "Arrange", SP_MID_SUB_ARRANGE);
    add_sub_item(m, "Select Layer", SP_MID_SUB_SEL_LAYER);
    add_sep(m);
    add_item(m, "Merge Down", 0, SP_CMD_LAYER_MERGE_DOWN);
    add_item(m, "Flatten Image", 0, SP_CMD_LAYER_FLATTEN);

    /* Layer > New Adjustment Layer (153): 8 items <= 31 */
    sub = add_menu(model, SP_MID_SUB_LAYER_ADJ, "New Adjustment Layer", 1);
    add_item(sub, "Levels...", 0, SP_CMD_LAYER_ADJ_LEVELS);
    add_item(sub, "Curves...", 0, SP_CMD_LAYER_ADJ_CURVES);
    add_item(sub, "Hue/Saturation...", 0, SP_CMD_LAYER_ADJ_HUESAT);
    add_item(sub, "Color Balance...", 0, SP_CMD_LAYER_ADJ_COLORBAL);
    add_item(sub, "Brightness/Contrast...", 0, SP_CMD_LAYER_ADJ_BRIGHTCON);
    add_item(sub, "Invert", 0, SP_CMD_LAYER_ADJ_INVERT);
    add_item(sub, "Posterize...", 0, SP_CMD_LAYER_ADJ_POSTERIZE);
    add_item(sub, "Threshold...", 0, SP_CMD_LAYER_ADJ_THRESHOLD);

    /* Layer > Blend Mode (143): 28 Photoshop modes + More Blend Modes (29 <= 31). */
    sub = add_menu(model, SP_MID_SUB_BLEND, "Blend Mode", 1);
    for (i = 0; i < 28u; ++i) {
        add_item(sub, kBlendLabels[i], 0, SP_CMD_BLEND_MODE_BASE + (int)i);
    }
    add_sub_item(sub, "More Blend Modes", SP_MID_SUB_BLEND_MORE);

    /* Layer > Blend Mode > More Blend Modes (144): 6 Paint.NET modes (6 <= 31). */
    sub = add_menu(model, SP_MID_SUB_BLEND_MORE, "More Blend Modes", 1);
    for (i = 28u; i < SP_BLEND_MODE_COUNT; ++i) {
        add_item(sub, kBlendLabels[i], 0, SP_CMD_BLEND_MODE_BASE + (int)i);
    }

    /* Layer > Opacity (145) */
    sub = add_menu(model, SP_MID_SUB_OPACITY, "Opacity", 1);
    add_item(sub, "Opacity -10%", 0, SP_CMD_OPACITY_DEC10);
    add_item(sub, "Opacity +10%", 0, SP_CMD_OPACITY_INC10);
    add_item(sub, "Opacity -1%", 0, SP_CMD_OPACITY_DEC1);
    add_item(sub, "Opacity +1%", 0, SP_CMD_OPACITY_INC1);
    add_sep(sub);
    add_item(sub, "Set 10%", 0, SP_CMD_OPACITY_10);
    add_item(sub, "Set 25%", 0, SP_CMD_OPACITY_25);
    add_item(sub, "Set 50%", 0, SP_CMD_OPACITY_50);
    add_item(sub, "Set 73%", 0, SP_CMD_OPACITY_73);
    add_item(sub, "Set 75%", 0, SP_CMD_OPACITY_75);
    add_item(sub, "Set 100%", 0, SP_CMD_OPACITY_100);

    /* Layer > Layer Mask (146) */
    sub = add_menu(model, SP_MID_SUB_MASK, "Layer Mask", 1);
    add_item(sub, "Reveal All", 0, SP_CMD_LAYER_MASK_ADD);
    add_item(sub, "From Selection", 0, SP_CMD_LAYER_MASK_SEL);
    add_sep(sub);
    add_item(sub, "Toggle Enabled", 0, SP_CMD_LAYER_MASK_TOGGLE);
    add_item(sub, "Invert Mask", 0, SP_CMD_LAYER_MASK_INVERT);
    add_item(sub, "Delete Mask", 0, SP_CMD_LAYER_MASK_DELETE);

    /* Layer > Arrange (147) */
    sub = add_menu(model, SP_MID_SUB_ARRANGE, "Arrange", 1);
    add_item(sub, "Move Up", 0, SP_CMD_LAYER_MOVE_UP);
    add_item(sub, "Move Down", 0, SP_CMD_LAYER_MOVE_DOWN);
    add_sep(sub);
    add_item(sub, "Next Layer", 0, SP_CMD_LAYER_NEXT);
    add_item(sub, "Previous Layer", 0, SP_CMD_LAYER_PREV);

    /* Layer > Select Layer (148) */
    sub = add_menu(model, SP_MID_SUB_SEL_LAYER, "Select Layer", 1);
    if (st && st->layer_count > 0) {
        for (i = 0; i < st->layer_count && i < SP_MAX_LAYERS; ++i) {
            char lbl[SP_MENU_LABEL_MAX];
            snprintf(lbl, sizeof(lbl), "%u: %s", (unsigned)(i + 1u), st->layers[i].name);
            add_item(sub, lbl, (i < 9u) ? (char)('1' + i) : 0, SP_CMD_SELECT_LAYER_BASE + (int)i);
        }
    } else {
        for (i = 0; i < 9u; ++i) {
            char lbl[SP_MENU_LABEL_MAX];
            snprintf(lbl, sizeof(lbl), "Layer %u", (unsigned)(i + 1u));
            add_item(sub, lbl, (char)('1' + i), SP_CMD_SELECT_LAYER_1 + (int)i);
        }
    }

    /* Type menu (137): exact upstream PhotoCraft 10-menu slot between Layer and Select (11 <= 31). */
    m = add_menu(model, SP_MID_TYPE, "Type", 0);
    add_item(m, "Add Type Layer...", 0, SP_CMD_TYPE_NEW_LAYER);
    add_item(m, "Edit Type Layer...", 0, SP_CMD_TYPE_EDIT_LAYER);
    add_sep(m);
    add_sub_item(m, "Size", SP_MID_SUB_TYPE_SIZE);
    add_sub_item(m, "Weight", SP_MID_SUB_TYPE_WEIGHT);
    add_sub_item(m, "Alignment", SP_MID_SUB_TYPE_ALIGN);
    add_sep(m);
    add_item(m, "Increase Size", 0, SP_CMD_TYPE_SIZE_INC);
    add_item(m, "Decrease Size", 0, SP_CMD_TYPE_SIZE_DEC);
    add_sep(m);
    add_item(m, "Rasterize Type Layer", 0, SP_CMD_TYPE_RASTERIZE);

    /* Type > Size (154): 6 presets <= 31 */
    sub = add_menu(model, SP_MID_SUB_TYPE_SIZE, "Size", 1);
    add_item(sub, "12 pt", 0, SP_CMD_TYPE_SIZE_12);
    add_item(sub, "18 pt", 0, SP_CMD_TYPE_SIZE_18);
    add_item(sub, "24 pt", 0, SP_CMD_TYPE_SIZE_24);
    add_item(sub, "36 pt", 0, SP_CMD_TYPE_SIZE_36);
    add_item(sub, "48 pt", 0, SP_CMD_TYPE_SIZE_48);
    add_item(sub, "72 pt", 0, SP_CMD_TYPE_SIZE_72);

    /* Type > Weight (155): 4 weights <= 31 */
    sub = add_menu(model, SP_MID_SUB_TYPE_WEIGHT, "Weight", 1);
    add_item(sub, "Regular (400)", 0, SP_CMD_TYPE_WEIGHT_400);
    add_item(sub, "Medium (500)", 0, SP_CMD_TYPE_WEIGHT_500);
    add_item(sub, "SemiBold (600)", 0, SP_CMD_TYPE_WEIGHT_600);
    add_item(sub, "Bold (700)", 0, SP_CMD_TYPE_WEIGHT_700);

    /* Type > Alignment (156): 3 alignments <= 31 */
    sub = add_menu(model, SP_MID_SUB_TYPE_ALIGN, "Alignment", 1);
    add_item(sub, "Left", 0, SP_CMD_TYPE_ALIGN_LEFT);
    add_item(sub, "Center", 0, SP_CMD_TYPE_ALIGN_CENTER);
    add_item(sub, "Right", 0, SP_CMD_TYPE_ALIGN_RIGHT);

    /* Select menu (133) */
    m = add_menu(model, SP_MID_SELECT, "Select", 0);
    add_item(m, "All", 'A', SP_CMD_SELECT_ALL);
    add_item(m, "Deselect", 'D', SP_CMD_SELECT_NONE);
    add_item(m, "Inverse", 0, SP_CMD_SELECT_INVERT);
    add_sep(m);
    add_sub_item(m, "Modify", SP_MID_SUB_SEL_MODIFY);

    /* Select > Modify (149) */
    sub = add_menu(model, SP_MID_SUB_SEL_MODIFY, "Modify", 1);
    add_item(sub, "Feather...", 0, SP_CMD_SELECT_FEATHER);
    add_item(sub, "Expand...", 0, SP_CMD_SELECT_EXPAND);
    add_item(sub, "Contract...", 0, SP_CMD_SELECT_CONTRACT);

    /* Filter menu (134) auto-populated from OP_SCHEMA filter + gallery categories */
    m = add_menu(model, SP_MID_FILTER, "Filter", 0);
    add_item(m, "Last Filter", 'F', SP_CMD_LAST_FILTER);
    add_item(m, "Filter Gallery...", 0, SP_CMD_FILTER_GALLERY);
    add_item(m, "Liquify...", 0, SP_CMD_FILTER_LIQUIFY);
    add_sep(m);
    {
        static const char *const kFilterGroups[] = {
            "Blur", "Blur Gallery", "Distort", "Noise", "Pixelate",
            "Render", "Sharpen", "Stylize", "Video", "Other"
        };
        static const char *const kGalleryLabels[3] = {
            "Gallery: Artistic",
            "Gallery: Brush & Sketch",
            "Gallery: Distort & Texture"
        };
        size_t g;
        for (g = 0; g < sizeof(kFilterGroups) / sizeof(kFilterGroups[0]); ++g) {
            int sid = next_filt_id++;
            sub = add_menu(model, sid, kFilterGroups[g], 1);
            if (cat && cat->cmd_count > 0) {
                for (i = 0; i < cat->cmd_count && sub->item_count < SP_MENU_MAX_ITEMS; ++i) {
                    if (cat->cmds[i].category == SP_CAT_FILTER &&
                        strcmp(cat->cmds[i].menu_group, kFilterGroups[g]) == 0) {
                        add_item(sub, cat->cmds[i].label, 0, SP_CMD_SCHEMA_BASE + (int)i);
                    }
                }
            }
            if (sub->item_count == 0) {
                add_item(sub, "(Connect Engine)", 0, 0);
            }
            add_sub_item(m, kFilterGroups[g], sid);
        }
        add_sep(m);
        for (g = 0; g < 3u; ++g) {
            int sid = next_filt_id++;
            sub = add_menu(model, sid, kGalleryLabels[g], 1);
            if (cat && cat->cmd_count > 0) {
                for (i = 0; i < cat->cmd_count && sub->item_count < SP_MENU_MAX_ITEMS; ++i) {
                    if (cat->cmds[i].category == SP_CAT_GALLERY &&
                        group_matches_gallery(cat->cmds[i].menu_group, (int)g)) {
                        add_item(sub, cat->cmds[i].label, 0, SP_CMD_SCHEMA_BASE + (int)i);
                    }
                }
            }
            if (sub->item_count == 0) {
                add_item(sub, "(Connect Engine)", 0, 0);
            }
            add_sub_item(m, kGalleryLabels[g], sid);
        }
    }

    /* View menu (135): 16 items <= 31 */
    m = add_menu(model, SP_MID_VIEW, "View", 0);
    add_item(m, "Zoom In", '+', SP_CMD_ZOOM_IN);
    add_item(m, "Zoom Out", '-', SP_CMD_ZOOM_OUT);
    add_item(m, "Fit Window", 0, SP_CMD_ZOOM_FIT);
    add_item(m, "Actual Pixels (100%)", '0', SP_CMD_ZOOM_ACTUAL);
    add_sub_item(m, "Zoom Level", SP_MID_SUB_ZOOM);
    add_sep(m);
    add_item(m, "Rulers", 'R', SP_CMD_VIEW_RULERS);
    add_sub_item(m, "Guides", SP_MID_SUB_GUIDES);
    add_item(m, "Grid", 0, SP_CMD_VIEW_GRID);
    add_item(m, "Snap", 0, SP_CMD_VIEW_SNAP);
    add_sep(m);
    add_item(m, "Document Tabs", 0, SP_CMD_VIEW_DOC_TABS);
    add_item(m, "Contextual Task Bar", 0, SP_CMD_VIEW_TASK_BAR);
    add_sep(m);
    add_item(m, "Toggle Live Preview", 0, SP_CMD_PREVIEW_TOGGLE);
    add_item(m, "Clear Preview", 0, SP_CMD_PREVIEW_CLEAR);

    /* View > Guides (157): 4 items <= 31 */
    sub = add_menu(model, SP_MID_SUB_GUIDES, "Guides", 1);
    add_item(sub, "New Guide...", 0, SP_CMD_VIEW_GUIDE_NEW);
    add_item(sub, "Clear Guides", 0, SP_CMD_VIEW_GUIDE_CLEAR);
    add_sep(sub);
    add_item(sub, "Show Guides", 0, SP_CMD_VIEW_GUIDES);

    /* View > Zoom Level (150) */
    sub = add_menu(model, SP_MID_SUB_ZOOM, "Zoom Level", 1);
    for (i = 0; i < SP_ZOOM_PRESET_COUNT; ++i) {
        char lbl[16];
        snprintf(lbl, sizeof(lbl), "%d%%", kZoomPresets[i]);
        add_item(sub, lbl, 0, SP_CMD_ZOOM_PRESET_BASE + (int)i);
    }

    /* Window menu (136): 5 tabbed dock groups + Tools/Options/Task Bar + open docs (<= 16 <= 31). */
    m = add_menu(model, SP_MID_WINDOW, "Window", 0);
    add_item(m, "Color / Swatches", 0, SP_CMD_WIN_DOCK_COLOR);
    add_item(m, "Properties / Adjustments / Brushes", 0, SP_CMD_WIN_DOCK_PROPS);
    add_item(m, "Layers / Channels / Paths", 'L', SP_CMD_WIN_DOCK_LAYERS);
    add_item(m, "History / Actions", 0, SP_CMD_WIN_DOCK_HISTORY);
    add_item(m, "Navigator / Info / Histogram", 0, SP_CMD_WIN_DOCK_NAV);
    add_sep(m);
    add_item(m, "Tools", 0, SP_CMD_WIN_TOOLS);
    add_item(m, "Tool Options", 0, SP_CMD_WIN_OPTIONS);
    add_item(m, "Contextual Task Bar", 0, SP_CMD_WIN_TASK_BAR);
    add_sep(m);
    add_item(m, "Reset Workspace Layout", 0, SP_CMD_WIN_RESET_LAYOUT);
    if (doc_titles && doc_slot_ids && doc_count > 0u) {
        add_sep(m);
        for (i = 0; i < doc_count && i < 4u && m->item_count < SP_MENU_MAX_ITEMS; ++i) {
            char lbl[SP_MENU_LABEL_MAX];
            snprintf(lbl, sizeof(lbl), "%s",
                     (doc_titles[i] && doc_titles[i][0]) ? doc_titles[i] : "Untitled");
            add_item(m, lbl, 0, SP_CMD_WIN_DOC_BASE + doc_slot_ids[i]);
        }
    }

    /* Help menu (138): exact upstream PhotoCraft 10-menu bar (4 <= 31). */
    m = add_menu(model, SP_MID_HELP, "Help", 0);
    add_item(m, "About SheepPhoto...", 0, SP_CMD_ABOUT);
    add_sep(m);
    add_item(m, "Keyboard Shortcuts...", 0, SP_CMD_HELP_SHORTCUTS);
    add_item(m, "Engine Capabilities...", 0, SP_CMD_HELP_CAPABILITIES);

    return sp_menus_validate_limits(model);
}

const SpMenuDef *sp_menus_find(const SpMenuModel *model, int menu_id)
{
    uint32_t i;
    if (!model) return NULL;
    for (i = 0; i < model->menu_count; ++i) {
        if (model->menus[i].menu_id == menu_id) return &model->menus[i];
    }
    return NULL;
}

int sp_menus_lookup_cmd(const SpMenuModel *model, int menu_id, int item_index_1based)
{
    const SpMenuDef *m = sp_menus_find(model, menu_id);
    if (!m || item_index_1based < 1 || (uint32_t)item_index_1based > m->item_count) return 0;
    return m->items[item_index_1based - 1].cmd_id;
}

int sp_menus_validate_limits(const SpMenuModel *model)
{
    uint32_t i;
    if (!model || model->menu_count == 0) return 0;
    for (i = 0; i < model->menu_count; ++i) {
        if (model->menus[i].item_count > SP_MENU_MAX_ITEMS) return 0;
    }
    return 1;
}

int sp_menus_command_enabled(const SpAppState *st, int cmd_id,
                             int engine_ready, const SpSchemaCatalog *cat)
{
    if (!st || cmd_id == 0 || cmd_id == SP_CMD_DIVIDER) return 0;
    if (cmd_id == SP_CMD_QUIT) return 1;
    if (st->in_modal || st->modal_depth > 0) return 0;
    if (cmd_id == SP_CMD_CANCEL) return (st->pending_op != SP_PEND_NONE) ? 1 : 0;
    if (st->pending_op != SP_PEND_NONE) return 0;
    if (cmd_id == SP_CMD_ABOUT || cmd_id == SP_CMD_HELP_SHORTCUTS ||
        cmd_id == SP_CMD_HELP_CAPABILITIES) return 1;

    if (cmd_id >= SP_CMD_WIN_TOOLS && cmd_id <= SP_CMD_WIN_INFO) return 1;
    if (cmd_id >= SP_CMD_WIN_DOCK_COLOR && cmd_id <= SP_CMD_WIN_TASK_BAR) return 1;
    if (cmd_id >= SP_CMD_WIN_DOC_BASE && cmd_id < SP_CMD_WIN_DOC_BASE + 4) return 1;
    if (cmd_id == SP_CMD_VIEW_RULERS || cmd_id == SP_CMD_VIEW_GUIDES ||
        cmd_id == SP_CMD_VIEW_GRID || cmd_id == SP_CMD_VIEW_SNAP ||
        cmd_id == SP_CMD_VIEW_TASK_BAR || cmd_id == SP_CMD_VIEW_DOC_TABS) return 1;
    if (cmd_id == SP_CMD_CLOSE_DOC) return st->doc_loaded ? 1 : 0;
    if (cmd_id == SP_CMD_OPEN || cmd_id == SP_CMD_NEW_SAMPLE ||
        cmd_id == SP_CMD_RECOVER || cmd_id == SP_CMD_RECONNECT) return 1;
    if (cmd_id == SP_CMD_NEW_DOC) return engine_ready ? 1 : 0;

    if (!st->doc_loaded) return 0;

    if (cmd_id == SP_CMD_VIEW_GUIDE_NEW) return 1;
    if (cmd_id == SP_CMD_VIEW_GUIDE_CLEAR) return st->guide_count > 0u ? 1 : 0;
    if (cmd_id >= SP_CMD_EDIT_CUT && cmd_id <= SP_CMD_EDIT_FREE_TRANSFORM) {
        return (engine_ready && st->layer_count > 0u) ? 1 : 0;
    }
    if (cmd_id == SP_CMD_LAYER_STYLES || cmd_id == SP_CMD_LAYER_RASTERIZE) {
        return (engine_ready && st->layer_count > 0u) ? 1 : 0;
    }
    if (cmd_id >= SP_CMD_LAYER_ADJ_LEVELS && cmd_id <= SP_CMD_LAYER_ADJ_THRESHOLD) {
        return engine_ready ? 1 : 0;
    }
    if (cmd_id == SP_CMD_TYPE_NEW_LAYER) return engine_ready ? 1 : 0;
    if (cmd_id == SP_CMD_TYPE_EDIT_LAYER || cmd_id == SP_CMD_TYPE_RASTERIZE) {
        return (engine_ready && st->selected_layer < st->layer_count &&
                st->layers[st->selected_layer].is_text) ? 1 : 0;
    }
    if (cmd_id >= SP_CMD_TYPE_SIZE_INC && cmd_id <= SP_CMD_TYPE_ALIGN_RIGHT) return 1;

    if (cmd_id == SP_CMD_EXPORT_STUDIO) return engine_ready ? 1 : 0;
    if (cmd_id >= SP_CMD_EXPORT_PNG && cmd_id <= SP_CMD_EXPORT_PSD) return engine_ready ? 1 : 0;
    if (cmd_id == SP_CMD_DOC_RESIZE || cmd_id == SP_CMD_DOC_CANVAS_SIZE ||
        cmd_id == SP_CMD_DOC_CROP || cmd_id == SP_CMD_DOC_ROTATE_90CW ||
        cmd_id == SP_CMD_DOC_ROTATE_90CCW || cmd_id == SP_CMD_DOC_ROTATE_180 ||
        cmd_id == SP_CMD_DOC_FLIP_H || cmd_id == SP_CMD_DOC_FLIP_V ||
        cmd_id == SP_CMD_DOC_HISTOGRAM) return engine_ready ? 1 : 0;
    if (cmd_id == SP_CMD_LAYER_EDIT_TEXT) {
        return (engine_ready && st->selected_layer < st->layer_count &&
                st->layers[st->selected_layer].is_text) ? 1 : 0;
    }
    if (cmd_id >= SP_CMD_LAYER_NEW && cmd_id <= SP_CMD_LAYER_MASK_DELETE) {
        if (!engine_ready) return 0;
        if (cmd_id == SP_CMD_LAYER_MOVE_UP) {
            /* engine.rs doc.layers is bottom-to-top: Moving UP increases index. */
            return (st->layer_count > 1u && st->selected_layer + 1u < st->layer_count) ? 1 : 0;
        }
        if (cmd_id == SP_CMD_LAYER_MOVE_DOWN) {
            /* Moving DOWN decreases index toward BackgroundCanvas (0). */
            return (st->layer_count > 1u && st->selected_layer > 0u) ? 1 : 0;
        }
        if (cmd_id == SP_CMD_LAYER_MASK_TOGGLE || cmd_id == SP_CMD_LAYER_MASK_INVERT ||
            cmd_id == SP_CMD_LAYER_MASK_DELETE) {
            return (st->selected_layer < st->layer_count &&
                    st->layers[st->selected_layer].has_mask) ? 1 : 0;
        }
        return (st->layer_count > 0 || cmd_id == SP_CMD_LAYER_NEW || cmd_id == SP_CMD_LAYER_NEW_GROUP);
    }
    if (cmd_id >= SP_CMD_SELECT_ALL && cmd_id <= SP_CMD_SELECT_CONTRACT) {
        if (!engine_ready) return 0;
        if (cmd_id == SP_CMD_SELECT_NONE || cmd_id == SP_CMD_SELECT_FEATHER ||
            cmd_id == SP_CMD_SELECT_EXPAND || cmd_id == SP_CMD_SELECT_CONTRACT) {
            return st->has_selection ? 1 : 0;
        }
        return 1;
    }
    if (cmd_id == SP_CMD_FILTER_LIQUIFY) return (engine_ready && st->layer_count > 0u) ? 1 : 0;
    if (cmd_id == SP_CMD_LAST_FILTER || cmd_id == SP_CMD_FILTER_GALLERY) return engine_ready ? 1 : 0;
    if (cmd_id == SP_CMD_PREVIEW_CLEAR) return (engine_ready && st->has_preview) ? 1 : 0;
    if (cmd_id == SP_CMD_PREVIEW_TOGGLE) return 1;
    if (cmd_id >= SP_CMD_SCHEMA_BASE) {
        int idx = cmd_id - SP_CMD_SCHEMA_BASE;
        return (engine_ready && cat && idx >= 0 && (uint32_t)idx < cat->cmd_count) ? 1 : 0;
    }
    return sp_state_command_enabled(st, cmd_id);
}

#if !defined(SP_HOST_TEST)

static MenuHandle s_mac_menus[SP_MENU_MAX_MENUS];
static int        s_mac_menu_ids[SP_MENU_MAX_MENUS];
static uint32_t   s_mac_menu_count = 0;

/* Track items appended to Mac OS 9's built-in Balloon Help menu to avoid Help | Help. */
static MenuHandle s_os_help_menu = NULL;
static short      s_os_help_menu_id = 0;
static short      s_os_help_first_added = 0;
static short      s_os_help_item_start = 0;
static short      s_os_help_added_count = 0;

static void append_model_item_mac(MenuHandle mh, short item_idx,
                                  const SpMenuItemDef *it)
{
    Str255 pstr;
    char mstr[SP_MENU_LABEL_MAX + 8u];
    if (it->cmd_id == 0 && it->submenu_id == 0 && strcmp(it->label, "-") == 0) {
        AppendMenu(mh, (ConstStr255Param)"\002(-");
    } else {
        /* Set literal item text via SetMenuItemText so dynamic names containing
           '/', ';', '^', '!', '<', '(', '-' never trigger Menu Manager metacharacters. */
        sp_utf8_to_macroman(it->label, mstr, sizeof(mstr));
        LabPString(pstr, mstr);
        AppendMenu(mh, (ConstStr255Param)"\001 ");
        SetMenuItemText(mh, item_idx, pstr);
        if (it->submenu_id != 0) {
            /* Classic Mac OS hierarchical submenu attachment: hMenuCmd = 0x1B. */
            SetItemCmd(mh, item_idx, 0x1B);
            SetItemMark(mh, item_idx, (short)it->submenu_id);
        } else if (it->key != 0) {
            SetItemCmd(mh, item_idx, (short)(unsigned char)it->key);
        }
    }
}

void sp_menus_dispose_mac(void)
{
    uint32_t i;
    /* Remove only SheepPhoto's appended items from the OS Help menu; never dispose it. */
    if (s_os_help_menu && s_os_help_added_count > 0 && s_os_help_first_added > 0) {
        short k;
        for (k = 0; k < s_os_help_added_count; ++k) {
            if (CountMItems(s_os_help_menu) >= s_os_help_first_added) {
                DeleteMenuItem(s_os_help_menu, s_os_help_first_added);
            }
        }
    }
    s_os_help_menu = NULL;
    s_os_help_menu_id = 0;
    s_os_help_first_added = 0;
    s_os_help_item_start = 0;
    s_os_help_added_count = 0;

    /* Only remove SheepPhoto's own menu bar + hierarchical menus so palette
       popup menus (960, 970, 971) stay registered across schema rebuilds! */
    for (i = 0; i < s_mac_menu_count; ++i) {
        if (s_mac_menu_ids[i] != 0) {
            DeleteMenu((short)s_mac_menu_ids[i]);
        }
        if (s_mac_menus[i]) {
            DisposeMenu(s_mac_menus[i]);
            s_mac_menus[i] = NULL;
        }
        s_mac_menu_ids[i] = 0;
    }
    s_mac_menu_count = 0;
}

void sp_menus_install_mac(const SpMenuModel *model)
{
    uint32_t i, j;
    Str255 pstr;
    char mstr[SP_MENU_LABEL_MAX + 8u];
    if (!model) return;
    sp_menus_dispose_mac();

    for (i = 0; i < model->menu_count && s_mac_menu_count < SP_MENU_MAX_MENUS; ++i) {
        const SpMenuDef *md = &model->menus[i];
        MenuHandle mh;

        if (md->menu_id == SP_MID_HELP) {
            MenuHandle help_mh = NULL;
            if (HMGetHelpMenuHandle(&help_mh) == noErr && help_mh != NULL) {
                short orig = CountMItems(help_mh);
                short sep = (orig > 0) ? 1 : 0;
                if ((int)orig + (int)sep + (int)md->item_count <= (int)SP_MENU_MAX_ITEMS) {
                    short idx = (short)(orig + 1);
                    s_os_help_menu = help_mh;
                    s_os_help_menu_id = (*help_mh)->menuID;
                    s_os_help_first_added = idx;
                    if (sep) {
                        AppendMenu(help_mh, (ConstStr255Param)"\002(-");
                        idx++;
                    }
                    s_os_help_item_start = idx;
                    for (j = 0; j < md->item_count; ++j) {
                        append_model_item_mac(help_mh, (short)(idx + (short)j),
                                              &md->items[j]);
                    }
                    s_os_help_added_count = (short)(sep + (short)md->item_count);
                    continue;
                }
            }
        }

        sp_utf8_to_macroman(md->title, mstr, sizeof(mstr));
        LabPString(pstr, mstr);
        mh = NewMenu((short)md->menu_id, pstr);
        if (!mh) continue;

        if (md->menu_id == SP_MID_APPLE) {
            LabPString(pstr, "About SheepPhoto...");
            AppendMenu(mh, pstr);
            AppendMenu(mh, (ConstStr255Param)"\002(-");
            AppendResMenu(mh, 'DRVR');
        } else {
            for (j = 0; j < md->item_count; ++j) {
                append_model_item_mac(mh, (short)(j + 1u), &md->items[j]);
            }
        }

        InsertMenu(mh, md->is_submenu ? -1 : 0);
        s_mac_menus[s_mac_menu_count] = mh;
        s_mac_menu_ids[s_mac_menu_count] = md->menu_id;
        s_mac_menu_count++;
    }
    DrawMenuBar();
}

static MenuHandle find_mac_menu(int menu_id)
{
    uint32_t i;
    for (i = 0; i < s_mac_menu_count; ++i) {
        if (s_mac_menu_ids[i] == menu_id) return s_mac_menus[i];
    }
    return NULL;
}

void sp_menus_sync_mac(const SpMenuModel *model, const SpAppState *st,
                       int engine_ready, const SpSchemaCatalog *cat)
{
    sp_menus_sync_mac_ex(model, st, engine_ready, cat, -1);
}

void sp_menus_sync_mac_ex(const SpMenuModel *model, const SpAppState *st,
                          int engine_ready, const SpSchemaCatalog *cat,
                          int active_doc_slot)
{
    uint32_t i, j;
    if (!model || !st) return;
    for (i = 0; i < model->menu_count; ++i) {
        const SpMenuDef *md = &model->menus[i];
        MenuHandle mh;
        short base_item = 1;
        if (md->menu_id == SP_MID_APPLE) continue;
        if (md->menu_id == SP_MID_HELP && s_os_help_menu != NULL) {
            mh = s_os_help_menu;
            base_item = s_os_help_item_start;
        } else {
            mh = find_mac_menu(md->menu_id);
        }
        if (!mh) continue;
        for (j = 0; j < md->item_count; ++j) {
            const SpMenuItemDef *it = &md->items[j];
            short item_idx = (short)(base_item + (short)j);
            if (it->submenu_id != 0) {
                EnableItem(mh, item_idx);
            } else if (it->cmd_id == 0) {
                DisableItem(mh, item_idx);
            } else {
                if (sp_menus_command_enabled(st, it->cmd_id, engine_ready, cat)) {
                    EnableItem(mh, item_idx);
                } else {
                    DisableItem(mh, item_idx);
                }
            }
            /* Checkmark active tool, preview toggle, palettes, and frontmost open document. */
            if (it->cmd_id == SP_CMD_PREVIEW_TOGGLE) {
                CheckItem(mh, item_idx, (Boolean)(st->preview_enabled ? true : false));
            } else if (it->cmd_id == SP_CMD_WIN_TOOLS) {
                CheckItem(mh, item_idx, (Boolean)(st->tools_palette_open ? true : false));
            } else if (it->cmd_id == SP_CMD_WIN_OPTIONS) {
                CheckItem(mh, item_idx, (Boolean)(st->options_palette_open ? true : false));
            } else if (it->cmd_id == SP_CMD_WIN_LAYERS) {
                CheckItem(mh, item_idx, (Boolean)(st->layers_palette_open ? true : false));
            } else if (it->cmd_id == SP_CMD_WIN_HISTORY) {
                CheckItem(mh, item_idx, (Boolean)(st->history_palette_open ? true : false));
            } else if (it->cmd_id == SP_CMD_WIN_COLOR) {
                CheckItem(mh, item_idx, (Boolean)(st->color_palette_open ? true : false));
            } else if (it->cmd_id == SP_CMD_WIN_INFO) {
                CheckItem(mh, item_idx, (Boolean)(st->info_palette_open ? true : false));
            } else if (it->cmd_id == SP_CMD_VIEW_RULERS) {
                CheckItem(mh, item_idx, (Boolean)(st->rulers_visible ? true : false));
            } else if (it->cmd_id == SP_CMD_VIEW_GUIDES) {
                CheckItem(mh, item_idx, (Boolean)(st->guides_visible ? true : false));
            } else if (it->cmd_id == SP_CMD_VIEW_GRID) {
                CheckItem(mh, item_idx, (Boolean)(st->grid_visible ? true : false));
            } else if (it->cmd_id == SP_CMD_VIEW_SNAP) {
                CheckItem(mh, item_idx, (Boolean)(st->snap_enabled ? true : false));
            } else if (it->cmd_id == SP_CMD_VIEW_DOC_TABS) {
                CheckItem(mh, item_idx, (Boolean)(st->doc_tabs_visible ? true : false));
            } else if (it->cmd_id == SP_CMD_VIEW_TASK_BAR || it->cmd_id == SP_CMD_WIN_TASK_BAR) {
                CheckItem(mh, item_idx, (Boolean)(st->task_bar_visible ? true : false));
            } else if (it->cmd_id == SP_CMD_WIN_DOCK_COLOR) {
                CheckItem(mh, item_idx, (Boolean)(st->dock_group_open[SP_DOCK_COLOR] ? true : false));
            } else if (it->cmd_id == SP_CMD_WIN_DOCK_PROPS) {
                CheckItem(mh, item_idx, (Boolean)(st->dock_group_open[SP_DOCK_PROPS] ? true : false));
            } else if (it->cmd_id == SP_CMD_WIN_DOCK_LAYERS) {
                CheckItem(mh, item_idx, (Boolean)(st->dock_group_open[SP_DOCK_LAYERS] ? true : false));
            } else if (it->cmd_id == SP_CMD_WIN_DOCK_HISTORY) {
                CheckItem(mh, item_idx, (Boolean)(st->dock_group_open[SP_DOCK_HISTORY] ? true : false));
            } else if (it->cmd_id == SP_CMD_WIN_DOCK_NAV) {
                CheckItem(mh, item_idx, (Boolean)(st->dock_group_open[SP_DOCK_NAV] ? true : false));
            } else if (it->cmd_id == SP_CMD_TYPE_ALIGN_LEFT) {
                CheckItem(mh, item_idx, (Boolean)(st->type_align == 0 ? true : false));
            } else if (it->cmd_id == SP_CMD_TYPE_ALIGN_CENTER) {
                CheckItem(mh, item_idx, (Boolean)(st->type_align == 1 ? true : false));
            } else if (it->cmd_id == SP_CMD_TYPE_ALIGN_RIGHT) {
                CheckItem(mh, item_idx, (Boolean)(st->type_align == 2 ? true : false));
            } else if (it->cmd_id == SP_CMD_TYPE_WEIGHT_400) {
                CheckItem(mh, item_idx, (Boolean)(st->type_weight == 400 ? true : false));
            } else if (it->cmd_id == SP_CMD_TYPE_WEIGHT_500) {
                CheckItem(mh, item_idx, (Boolean)(st->type_weight == 500 ? true : false));
            } else if (it->cmd_id == SP_CMD_TYPE_WEIGHT_600) {
                CheckItem(mh, item_idx, (Boolean)(st->type_weight == 600 ? true : false));
            } else if (it->cmd_id == SP_CMD_TYPE_WEIGHT_700) {
                CheckItem(mh, item_idx, (Boolean)(st->type_weight == 700 ? true : false));
            } else if (it->cmd_id >= SP_CMD_WIN_DOC_BASE && it->cmd_id < SP_CMD_WIN_DOC_BASE + 4) {
                CheckItem(mh, item_idx,
                          (Boolean)((it->cmd_id - SP_CMD_WIN_DOC_BASE) == active_doc_slot));
            } else if (it->cmd_id == SP_CMD_TOOL_MOVE) {
                CheckItem(mh, item_idx, (Boolean)(st->active_tool == SP_TOOL_MOVE));
            } else if (it->cmd_id == SP_CMD_TOOL_MARQUEE_RECT) {
                CheckItem(mh, item_idx, (Boolean)(st->active_tool == SP_TOOL_MARQUEE_RECT));
            } else if (it->cmd_id == SP_CMD_TOOL_MARQUEE_ELL) {
                CheckItem(mh, item_idx, (Boolean)(st->active_tool == SP_TOOL_MARQUEE_ELLIPSE));
            } else if (it->cmd_id == SP_CMD_TOOL_LASSO) {
                CheckItem(mh, item_idx, (Boolean)(st->active_tool == SP_TOOL_LASSO));
            } else if (it->cmd_id == SP_CMD_TOOL_MAGIC_WAND) {
                CheckItem(mh, item_idx, (Boolean)(st->active_tool == SP_TOOL_MAGIC_WAND));
            } else if (it->cmd_id == SP_CMD_TOOL_CROP) {
                CheckItem(mh, item_idx, (Boolean)(st->active_tool == SP_TOOL_CROP));
            } else if (it->cmd_id == SP_CMD_TOOL_BRUSH) {
                CheckItem(mh, item_idx, (Boolean)(st->active_tool == SP_TOOL_BRUSH));
            } else if (it->cmd_id == SP_CMD_TOOL_ERASER) {
                CheckItem(mh, item_idx, (Boolean)(st->active_tool == SP_TOOL_ERASER));
            } else if (it->cmd_id == SP_CMD_TOOL_TYPE) {
                CheckItem(mh, item_idx, (Boolean)(st->active_tool == SP_TOOL_TYPE));
            } else if (it->cmd_id == SP_CMD_TOOL_BUCKET) {
                CheckItem(mh, item_idx, (Boolean)(st->active_tool == SP_TOOL_BUCKET));
            } else if (it->cmd_id == SP_CMD_TOOL_GRADIENT) {
                CheckItem(mh, item_idx, (Boolean)(st->active_tool == SP_TOOL_GRADIENT));
            } else if (it->cmd_id == SP_CMD_TOOL_EYEDROPPER) {
                CheckItem(mh, item_idx, (Boolean)(st->active_tool == SP_TOOL_EYEDROPPER));
            } else if (it->cmd_id == SP_CMD_TOOL_HAND) {
                CheckItem(mh, item_idx, (Boolean)(st->active_tool == SP_TOOL_HAND));
            } else if (it->cmd_id == SP_CMD_TOOL_ZOOM) {
                CheckItem(mh, item_idx, (Boolean)(st->active_tool == SP_TOOL_ZOOM));
            } else if (it->cmd_id >= SP_CMD_TOOL_PENCIL && it->cmd_id <= SP_CMD_TOOL_SHAPE_LINE) {
                CheckItem(mh, item_idx,
                          (Boolean)(st->active_tool ==
                                    (SpTool)(SP_TOOL_PENCIL + (it->cmd_id - SP_CMD_TOOL_PENCIL))));
            }
        }
    }
}

int sp_menus_resolve_choice_mac(const SpMenuModel *model, long menu_choice)
{
    short mid = (short)(menu_choice >> 16);
    short item = (short)(menu_choice & 0xFFFF);
    if (mid == 0 || item <= 0) return 0;
    if (s_os_help_menu != NULL && mid == s_os_help_menu_id) {
        short rel = (short)(item - s_os_help_item_start + 1);
        if (rel >= 1) return sp_menus_lookup_cmd(model, SP_MID_HELP, (int)rel);
        return 0;
    }
    if (mid == SP_MID_APPLE) {
        if (item == 1) return SP_CMD_ABOUT;
        MenuHandle apple = find_mac_menu(SP_MID_APPLE);
        if (apple && item > 2) {
            Str255 name;
            GetMenuItemText(apple, item, name);
            OpenDeskAcc(name);
        }
        return 0;
    }
    return sp_menus_lookup_cmd(model, (int)mid, (int)item);
}

#endif /* !SP_HOST_TEST */
