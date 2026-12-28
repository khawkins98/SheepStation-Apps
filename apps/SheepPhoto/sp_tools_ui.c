#include "sp_tools_ui.h"
#include "sp_color_ui.h"
#include "shui_types.h"
#include "shui_dialog.h"

#include <stdio.h>
#include <string.h>

/* 2-column classic Photoshop layout: 7 rows of 25x25 cells, starting at (6, 6). */
static const SpTool kToolGrid[14] = {
    SP_TOOL_MOVE,            SP_TOOL_MARQUEE_RECT,
    SP_TOOL_MARQUEE_ELLIPSE, SP_TOOL_LASSO,
    SP_TOOL_MAGIC_WAND,      SP_TOOL_CROP,
    SP_TOOL_BRUSH,           SP_TOOL_ERASER,
    SP_TOOL_BUCKET,          SP_TOOL_GRADIENT,
    SP_TOOL_EYEDROPPER,      SP_TOOL_TYPE,
    SP_TOOL_HAND,            SP_TOOL_ZOOM
};

enum {
    kCellX0  = 6,
    kCellY0  = 6,
    kCellW   = 25,
    kCellH   = 25,
    kGap     = 2,
    kSwatchY = 200,
    /* M7 18-group flyout grid geometry (9 rows x 2 cols, fits 262px palette). */
    kFlyX0      = 6,
    kFlyY0      = 6,
    kFlyCellW   = 25,
    kFlyCellH   = 21,
    kFlyGap     = 2,
    kFlyRows    = 9,
    kFlySwatchY = 216
};

int sp_tools_hit_group_flyout(int lx, int ly, SpToolGroup *out_group)
{
    int col, row, idx;
    if (lx < kFlyX0 || ly < kFlyY0) return 0;
    col = (lx - kFlyX0) / (kFlyCellW + kFlyGap);
    row = (ly - kFlyY0) / (kFlyCellH + kFlyGap);
    if (col < 0 || col > 1 || row < 0 || row >= kFlyRows) return 0;
    if (((lx - kFlyX0) % (kFlyCellW + kFlyGap)) >= kFlyCellW) return 0;
    if (((ly - kFlyY0) % (kFlyCellH + kFlyGap)) >= kFlyCellH) return 0;
    idx = row * 2 + col;
    if (idx < 0 || idx >= (int)SP_TGROUP_COUNT) return 0;
    if (out_group) *out_group = (SpToolGroup)idx;
    return 1;
}

void sp_tools_brush_opt_layout(SpBrushOptLayout *out)
{
    if (!out) return;
    /* Sized for Classic Geneva 9pt with generous worst-case budgets ("Eraser",
     * "256", "100%") so labels, sliders, and readouts never overlap and the
     * rightmost readout clears >= SP_OPT_RIGHT_PAD (16 px) inside SP_OPT_MIN_W (540 px). */
    out->tool_name_x = 8;
    out->tool_name_w = 48;

    out->size.label = "Size";   out->size.worst_val = "256";
    out->size.label_x = 62;     out->size.label_w = 28;
    out->size.slider_x = 92;    out->size.slider_w = 46;
    out->size.val_x = 142;      out->size.val_w = 26;

    out->hard.label = "Hard";   out->hard.worst_val = "100%";
    out->hard.label_x = 174;    out->hard.label_w = 28;
    out->hard.slider_x = 204;   out->hard.slider_w = 46;
    out->hard.val_x = 254;      out->hard.val_w = 34;

    out->op.label = "Op";       out->op.worst_val = "100%";
    out->op.label_x = 294;      out->op.label_w = 16;
    out->op.slider_x = 312;     out->op.slider_w = 46;
    out->op.val_x = 362;        out->op.val_w = 34;

    out->flow.label = "Flow";   out->flow.worst_val = "100%";
    out->flow.label_x = 402;    out->flow.label_w = 28;
    out->flow.slider_x = 432;   out->flow.slider_w = 46;
    out->flow.val_x = 482;      out->flow.val_w = 36;
}

int sp_tools_hit_tool(int lx, int ly, SpTool *out_tool)
{
    int col, row, idx;
    if (lx < kCellX0 || ly < kCellY0) return 0;
    col = (lx - kCellX0) / (kCellW + kGap);
    row = (ly - kCellY0) / (kCellH + kGap);
    if (col < 0 || col > 1 || row < 0 || row > 6) return 0;
    if (((lx - kCellX0) % (kCellW + kGap)) >= kCellW) return 0;
    if (((ly - kCellY0) % (kCellH + kGap)) >= kCellH) return 0;
    idx = row * 2 + col;
    if (out_tool) *out_tool = kToolGrid[idx];
    return 1;
}

int sp_tools_hit_fg_swatch(int lx, int ly)
{
    return (lx >= 10 && lx <= 34 && ly >= kSwatchY && ly <= kSwatchY + 22);
}

int sp_tools_hit_bg_swatch(int lx, int ly)
{
    return (lx >= 24 && lx <= 48 && ly >= kSwatchY + 12 && ly <= kSwatchY + 34 &&
            !sp_tools_hit_fg_swatch(lx, ly));
}

int sp_tools_hit_swap(int lx, int ly)
{
    return (lx >= 38 && lx <= 56 && ly >= kSwatchY - 2 && ly <= kSwatchY + 12);
}

int sp_tools_hit_reset(int lx, int ly)
{
    return (lx >= 8 && lx <= 22 && ly >= kSwatchY + 25 && ly <= kSwatchY + 38);
}

static void fmt_hex_local(const uint8_t rgba[4], char out[8])
{
    static const char kHex[17] = "0123456789ABCDEF";
    out[0] = '#';
    out[1] = kHex[(rgba[0] >> 4) & 0x0Fu];
    out[2] = kHex[rgba[0] & 0x0Fu];
    out[3] = kHex[(rgba[1] >> 4) & 0x0Fu];
    out[4] = kHex[rgba[1] & 0x0Fu];
    out[5] = kHex[(rgba[2] >> 4) & 0x0Fu];
    out[6] = kHex[rgba[2] & 0x0Fu];
    out[7] = '\0';
}

int sp_tools_options_summary(const SpAppState *st, char *out, size_t cap)
{
    char hex[8];
    int n;
    if (!st || !out || cap == 0u) return 0;
    switch (st->active_tool) {
    case SP_TOOL_BRUSH:
    case SP_TOOL_ERASER:
        n = snprintf(out, cap, "Size %d  Hard %d%%  Op %d%%  Flow %d%%",
                     st->brush_size, st->brush_hardness,
                     st->brush_opacity, st->brush_flow);
        break;
    case SP_TOOL_MARQUEE_RECT:
    case SP_TOOL_MARQUEE_ELLIPSE:
    case SP_TOOL_LASSO:
        n = snprintf(out, cap, "Feather %d px  Anti-alias %s",
                     st->marquee_feather, st->marquee_anti_alias ? "On" : "Off");
        break;
    case SP_TOOL_MAGIC_WAND:
    case SP_TOOL_BUCKET:
        n = snprintf(out, cap, "Tol %d  Contiguous %s",
                     st->wand_tolerance, st->wand_contiguous ? "On" : "Off");
        break;
    case SP_TOOL_GRADIENT:
        n = snprintf(out, cap, "Style %s  Reverse %s  Op %d%%",
                     sp_gradient_shape_name(st->gradient_shape),
                     st->gradient_reverse ? "On" : "Off",
                     st->gradient_opacity);
        break;
    case SP_TOOL_TYPE:
        n = snprintf(out, cap, "Size %d  Weight %d  Align %s",
                     st->type_size, st->type_weight,
                     st->type_align == 1 ? "Center" : (st->type_align == 2 ? "Right" : "Left"));
        break;
    case SP_TOOL_CROP:
        if (st->crop_live_active) {
            n = snprintf(out, cap, "Crop %d x %d px", st->crop_live_w, st->crop_live_h);
        } else {
            n = snprintf(out, cap, "Crop WxH: drag rect");
        }
        break;
    case SP_TOOL_MOVE:
        n = snprintf(out, cap, "dx %d  dy %d", st->move_last_dx, st->move_last_dy);
        break;
    case SP_TOOL_HAND:
    case SP_TOOL_ZOOM:
        n = snprintf(out, cap, "Zoom %d%%", st->zoom_pct);
        break;
    case SP_TOOL_EYEDROPPER:
        fmt_hex_local(st->has_sample ? st->sample_rgba : st->fg_rgba, hex);
        if (st->has_sample) {
            n = snprintf(out, cap, "%s  R%u G%u B%u",
                         hex, (unsigned)st->sample_rgba[0],
                         (unsigned)st->sample_rgba[1],
                         (unsigned)st->sample_rgba[2]);
        } else {
            n = snprintf(out, cap, "FG %s  Click to sample", hex);
        }
        break;
    default:
        return 0;
    }
    return (n > 0 && (size_t)n < cap) ? n : 0;
}

#if !defined(SP_HOST_TEST)
#include "LabKit.h"
#include "LabSave.h"
#include "Platinum.h"
#include "Selection.h"
#include "sp_dialog.h"

extern pascal LONGINT CreateNewWindow(UInt32 windowClass, UInt32 attributes,
                                      const Rect *contentBounds, WindowPtr *outWindow);
extern pascal LONGINT SetThemeWindowBackground(WindowPtr inWindow, short inBrush,
                                               Boolean inUpdate);
extern pascal LONGINT SetThemeBackground(short inBrush, short inDepth,
                                         Boolean inColorDev);
extern pascal LONGINT GetThemeBrushAsColor(short inBrush, short inDepth,
                                           Boolean inColorDev, RGBColor *outColor);
extern pascal OSErr   SetControlData(ControlHandle inControl, short inPart,
                                     ResType inTagName, LONGINT inSize, const void *inData);

static void theme_bg_apply(void)
{
    RGBColor tc;
    ForeColor(blackColor);
    if (SetThemeBackground(1 /* kThemeBrushDialogBackgroundActive */, 32, true) != 0) {
        if (GetThemeBrushAsColor(1, 32, true, &tc) == 0) {
            RGBBackColor(&tc);
        } else {
            tc.red = tc.green = tc.blue = 0xDDDDu;
            RGBBackColor(&tc);
        }
    }
}

static void theme_bg_push(RGBColor *saved_bg)
{
    GetBackColor(saved_bg);
    theme_bg_apply();
}

static void theme_bg_pop(RGBColor *saved_bg)
{
    RGBBackColor(saved_bg);
    ForeColor(blackColor);
}

enum {
    kFloatClass     = 5u,
    kFloatCloseAttr = 1u,
    kOptPopupTag    = 'mhan',
    /* Dedicated Options bar popup menu IDs (no collision with 970/971 in Layers). */
    kOptMenuGrad    = 960,
    kOptMenuWeight  = 961,
    kOptMenuAlign   = 962
};

/* Control reference tags for Options bar controls. */
enum {
    kRefSize      = 1,
    kRefHard      = 2,
    kRefOpac      = 3,
    kRefFlow      = 4,
    kRefFeather   = 5,
    kRefAA        = 6,
    kRefTol       = 7,
    kRefCont      = 8,
    kRefGradShape = 9,
    kRefGradRev   = 10,
    kRefGradOpac  = 11,
    kRefTypeSize  = 12,
    kRefTypeWt    = 13,
    kRefTypeAlign = 14,
    kRefInsertTxt = 15,
    kRefCropOk    = 16,
    kRefCropCan   = 17,
    kRefCenterLy  = 18,
    kRefZoom100   = 19,
    kRefZoomFit   = 20,
    kRefZoomIn    = 21,
    kRefZoomOut   = 22
};

static WindowPtr     s_tools_win = NULL;
static WindowPtr     s_opts_win = NULL;
static int           s_tools_w = 64;
static int           s_tools_h = 262;
static int           s_opts_w = 620;
static int           s_opts_h = 34;
static SpTool        s_group_tool[SP_TGROUP_COUNT];
static int           s_group_tool_init = 0;

static ControlHandle s_opt_size = NULL;
static ControlHandle s_opt_hard = NULL;
static ControlHandle s_opt_opac = NULL;
static ControlHandle s_opt_flow = NULL;
static ControlHandle s_opt_feather = NULL;
static ControlHandle s_opt_aa = NULL;
static ControlHandle s_opt_tol = NULL;
static ControlHandle s_opt_cont = NULL;
static ControlHandle s_opt_grad = NULL;
static ControlHandle s_opt_grad_rev = NULL;
static ControlHandle s_opt_grad_op = NULL;
static ControlHandle s_opt_type_sz = NULL;
static ControlHandle s_opt_type_wt = NULL;
static ControlHandle s_opt_type_al = NULL;
static ControlHandle s_opt_insert_txt = NULL;
static ControlHandle s_opt_crop_ok = NULL;
static ControlHandle s_opt_crop_can = NULL;
static ControlHandle s_opt_center = NULL;
static ControlHandle s_opt_z100 = NULL;
static ControlHandle s_opt_zfit = NULL;
static ControlHandle s_opt_zin = NULL;
static ControlHandle s_opt_zout = NULL;

static MenuHandle    s_grad_menu = NULL;
static MenuHandle    s_weight_menu = NULL;
static MenuHandle    s_align_menu = NULL;

WindowPtr sp_tools_ui_tools_win(void)   { return s_tools_win; }
WindowPtr sp_tools_ui_options_win(void) { return s_opts_win; }

static void ensure_group_tools_init(void)
{
    int g;
    if (s_group_tool_init) return;
    for (g = 0; g < (int)SP_TGROUP_COUNT; ++g) {
        s_group_tool[g] = sp_tool_group_first((SpToolGroup)g);
    }
    s_group_tool_init = 1;
}

void sp_tools_ui_note_tool_mac(SpTool tool)
{
    SpToolGroup g;
    ensure_group_tools_init();
    g = sp_tool_group_id(tool);
    if ((int)g >= 0 && (int)g < (int)SP_TGROUP_COUNT) {
        s_group_tool[(int)g] = tool;
    }
}

static int tool_to_cmd(SpTool t)
{
    switch (t) {
    case SP_TOOL_MOVE:            return SP_CMD_TOOL_MOVE;
    case SP_TOOL_BRUSH:           return SP_CMD_TOOL_BRUSH;
    case SP_TOOL_ERASER:          return SP_CMD_TOOL_ERASER;
    case SP_TOOL_MARQUEE_RECT:    return SP_CMD_TOOL_MARQUEE_RECT;
    case SP_TOOL_MARQUEE_ELLIPSE: return SP_CMD_TOOL_MARQUEE_ELL;
    case SP_TOOL_LASSO:           return SP_CMD_TOOL_LASSO;
    case SP_TOOL_MAGIC_WAND:      return SP_CMD_TOOL_MAGIC_WAND;
    case SP_TOOL_CROP:            return SP_CMD_TOOL_CROP;
    case SP_TOOL_BUCKET:          return SP_CMD_TOOL_BUCKET;
    case SP_TOOL_GRADIENT:        return SP_CMD_TOOL_GRADIENT;
    case SP_TOOL_EYEDROPPER:      return SP_CMD_TOOL_EYEDROPPER;
    case SP_TOOL_TYPE:            return SP_CMD_TOOL_TYPE;
    case SP_TOOL_HAND:            return SP_CMD_TOOL_HAND;
    case SP_TOOL_ZOOM:            return SP_CMD_TOOL_ZOOM;
    case SP_TOOL_PENCIL:          return SP_CMD_TOOL_PENCIL;
    case SP_TOOL_CLONE_STAMP:     return SP_CMD_TOOL_CLONE_STAMP;
    case SP_TOOL_SPOT_HEALING:    return SP_CMD_TOOL_SPOT_HEALING;
    case SP_TOOL_HEALING:         return SP_CMD_TOOL_HEALING;
    case SP_TOOL_DODGE:           return SP_CMD_TOOL_DODGE;
    case SP_TOOL_BURN:            return SP_CMD_TOOL_BURN;
    case SP_TOOL_SPONGE:          return SP_CMD_TOOL_SPONGE;
    case SP_TOOL_BLUR_BRUSH:      return SP_CMD_TOOL_BLUR_BRUSH;
    case SP_TOOL_SHARPEN_BRUSH:   return SP_CMD_TOOL_SHARPEN_BRUSH;
    case SP_TOOL_SMUDGE:          return SP_CMD_TOOL_SMUDGE;
    case SP_TOOL_BG_ERASER:       return SP_CMD_TOOL_BG_ERASER;
    case SP_TOOL_MAGIC_ERASER:    return SP_CMD_TOOL_MAGIC_ERASER;
    case SP_TOOL_COLOR_REPLACE:   return SP_CMD_TOOL_COLOR_REPLACE;
    case SP_TOOL_POLYGON_LASSO:   return SP_CMD_TOOL_POLYGON_LASSO;
    case SP_TOOL_QUICK_SELECT:    return SP_CMD_TOOL_QUICK_SELECT;
    case SP_TOOL_PEN:             return SP_CMD_TOOL_PEN;
    case SP_TOOL_PATH_SELECT:     return SP_CMD_TOOL_PATH_SELECT;
    case SP_TOOL_SHAPE_RECT:      return SP_CMD_TOOL_SHAPE_RECT;
    case SP_TOOL_SHAPE_ELLIPSE:   return SP_CMD_TOOL_SHAPE_ELLIPSE;
    case SP_TOOL_SHAPE_POLYGON:   return SP_CMD_TOOL_SHAPE_POLYGON;
    case SP_TOOL_SHAPE_LINE:      return SP_CMD_TOOL_SHAPE_LINE;
    default:                      return SP_CMD_TOOL_MOVE;
    }
}

/* Polished multi-tone Classic Platinum 16x16 icons (theme-safe via fg/paper/shade). */
static void draw_tool_glyph(SpTool tool, int x, int y, unsigned long fg, int active)
{
    Rect r;
    unsigned long hi = active ? fg : paper;
    unsigned long mid = active ? fg : shade;
    PenNormal();
    switch (tool) {
    case SP_TOOL_MOVE:
        /* Crisp classic pointer arrow with subtle drop highlight. */
        color(hi);
        MoveTo((short)(x + 6), (short)(y + 4)); LineTo((short)(x + 6), (short)(y + 13));
        color(fg);
        MoveTo((short)(x + 5), (short)(y + 2)); LineTo((short)(x + 5), (short)(y + 14));
        LineTo((short)(x + 8), (short)(y + 11)); LineTo((short)(x + 11), (short)(y + 15));
        LineTo((short)(x + 12), (short)(y + 14)); LineTo((short)(x + 10), (short)(y + 10));
        LineTo((short)(x + 14), (short)(y + 10)); LineTo((short)(x + 5), (short)(y + 2));
        break;
    case SP_TOOL_MARQUEE_RECT:
        SetRect(&r, (short)(x + 4), (short)(y + 5), (short)(x + 12), (short)(y + 12));
        color(hi); FrameRect(&r);
        color(fg);
        MoveTo((short)(x + 3), (short)(y + 4)); LineTo((short)(x + 5), (short)(y + 4));
        MoveTo((short)(x + 8), (short)(y + 4)); LineTo((short)(x + 10), (short)(y + 4));
        MoveTo((short)(x + 12), (short)(y + 4)); LineTo((short)(x + 13), (short)(y + 4));
        MoveTo((short)(x + 3), (short)(y + 13)); LineTo((short)(x + 5), (short)(y + 13));
        MoveTo((short)(x + 8), (short)(y + 13)); LineTo((short)(x + 10), (short)(y + 13));
        MoveTo((short)(x + 12), (short)(y + 13)); LineTo((short)(x + 13), (short)(y + 13));
        MoveTo((short)(x + 3), (short)(y + 6)); LineTo((short)(x + 3), (short)(y + 8));
        MoveTo((short)(x + 3), (short)(y + 10)); LineTo((short)(x + 3), (short)(y + 12));
        MoveTo((short)(x + 13), (short)(y + 6)); LineTo((short)(x + 13), (short)(y + 8));
        MoveTo((short)(x + 13), (short)(y + 10)); LineTo((short)(x + 13), (short)(y + 12));
        break;
    case SP_TOOL_MARQUEE_ELLIPSE:
        SetRect(&r, (short)(x + 3), (short)(y + 5), (short)(x + 14), (short)(y + 12));
        color(hi); FrameOval(&r);
        SetRect(&r, (short)(x + 2), (short)(y + 4), (short)(x + 15), (short)(y + 13));
        color(fg); FrameOval(&r);
        break;
    case SP_TOOL_LASSO:
        SetRect(&r, (short)(x + 3), (short)(y + 3), (short)(x + 14), (short)(y + 11));
        color(mid); FrameOval(&r);
        SetRect(&r, (short)(x + 2), (short)(y + 3), (short)(x + 13), (short)(y + 10));
        color(fg); FrameOval(&r);
        MoveTo((short)(x + 7), (short)(y + 10)); LineTo((short)(x + 5), (short)(y + 14));
        LineTo((short)(x + 4), (short)(y + 15));
        break;
    case SP_TOOL_MAGIC_WAND:
        PenSize(2, 2);
        color(mid);
        MoveTo((short)(x + 3), (short)(y + 14)); LineTo((short)(x + 9), (short)(y + 8));
        color(fg);
        MoveTo((short)(x + 2), (short)(y + 13)); LineTo((short)(x + 9), (short)(y + 6));
        color(paper);
        MoveTo((short)(x + 8), (short)(y + 7)); LineTo((short)(x + 10), (short)(y + 5));
        color(fg);
        PenNormal();
        MoveTo((short)(x + 11), (short)(y + 1)); LineTo((short)(x + 11), (short)(y + 3));
        MoveTo((short)(x + 11), (short)(y + 5)); LineTo((short)(x + 11), (short)(y + 7));
        MoveTo((short)(x + 8),  (short)(y + 4)); LineTo((short)(x + 10), (short)(y + 4));
        MoveTo((short)(x + 12), (short)(y + 4)); LineTo((short)(x + 14), (short)(y + 4));
        MoveTo((short)(x + 13), (short)(y + 2)); LineTo((short)(x + 14), (short)(y + 1));
        MoveTo((short)(x + 13), (short)(y + 6)); LineTo((short)(x + 14), (short)(y + 7));
        MoveTo((short)(x + 9),  (short)(y + 2)); LineTo((short)(x + 8),  (short)(y + 1));
        break;
    case SP_TOOL_CROP:
        color(mid);
        MoveTo((short)(x + 5), (short)(y + 3)); LineTo((short)(x + 5), (short)(y + 13));
        color(fg);
        MoveTo((short)(x + 4), (short)(y + 2)); LineTo((short)(x + 4), (short)(y + 12));
        LineTo((short)(x + 15), (short)(y + 12));
        MoveTo((short)(x + 2), (short)(y + 5)); LineTo((short)(x + 12), (short)(y + 5));
        LineTo((short)(x + 12), (short)(y + 15));
        MoveTo((short)(x + 10), (short)(y + 6)); LineTo((short)(x + 13), (short)(y + 3));
        break;
    case SP_TOOL_BRUSH:
        PenSize(2, 2);
        color(mid);
        MoveTo((short)(x + 13), (short)(y + 4)); LineTo((short)(x + 7), (short)(y + 10));
        color(fg);
        MoveTo((short)(x + 12), (short)(y + 2)); LineTo((short)(x + 6), (short)(y + 9));
        PenNormal();
        color(hi);
        MoveTo((short)(x + 11), (short)(y + 3)); LineTo((short)(x + 8), (short)(y + 6));
        color(fg);
        SetRect(&r, (short)(x + 2), (short)(y + 10), (short)(x + 7), (short)(y + 15));
        PaintOval(&r);
        break;
    case SP_TOOL_ERASER:
        boxFill(x + 3, y + 5, 11, 8, hi);
        boxFill(x + 3, y + 5, 6, 8, mid);
        SetRect(&r, (short)(x + 3), (short)(y + 5), (short)(x + 14), (short)(y + 13));
        color(fg); FrameRect(&r);
        MoveTo((short)(x + 9), (short)(y + 5)); LineTo((short)(x + 9), (short)(y + 12));
        break;
    case SP_TOOL_BUCKET:
        boxFill(x + 3, y + 5, 8, 8, hi);
        boxFill(x + 4, y + 9, 6, 3, mid);
        SetRect(&r, (short)(x + 3), (short)(y + 5), (short)(x + 11), (short)(y + 13));
        color(fg); FrameRect(&r);
        MoveTo((short)(x + 4), (short)(y + 5)); LineTo((short)(x + 7), (short)(y + 2));
        LineTo((short)(x + 10), (short)(y + 5));
        MoveTo((short)(x + 11), (short)(y + 8)); LineTo((short)(x + 14), (short)(y + 13));
        SetRect(&r, (short)(x + 13), (short)(y + 12), (short)(x + 15), (short)(y + 15));
        PaintOval(&r);
        break;
    case SP_TOOL_GRADIENT:
        boxFill(x + 3, y + 4, 3, 9, fg);
        boxFill(x + 6, y + 4, 3, 9, muted);
        boxFill(x + 9, y + 4, 3, 9, shade);
        boxFill(x + 12, y + 4, 2, 9, paper);
        SetRect(&r, (short)(x + 3), (short)(y + 4), (short)(x + 14), (short)(y + 13));
        color(fg); FrameRect(&r);
        break;
    case SP_TOOL_EYEDROPPER:
        color(mid);
        MoveTo((short)(x + 4), (short)(y + 14)); LineTo((short)(x + 11), (short)(y + 7));
        color(fg);
        MoveTo((short)(x + 3), (short)(y + 13)); LineTo((short)(x + 11), (short)(y + 5));
        PenSize(2, 2);
        MoveTo((short)(x + 10), (short)(y + 3)); LineTo((short)(x + 13), (short)(y + 6));
        PenNormal();
        break;
    case SP_TOOL_TYPE:
        color(mid);
        font(12, bold, mid);
        label(x + 5, y + 14, "T");
        font(12, bold, fg);
        label(x + 4, y + 13, "T");
        break;
    case SP_TOOL_HAND:
        boxFill(x + 4, y + 6, 9, 8, hi);
        SetRect(&r, (short)(x + 4), (short)(y + 6), (short)(x + 13), (short)(y + 14));
        color(fg); FrameRect(&r);
        MoveTo((short)(x + 6), (short)(y + 3)); LineTo((short)(x + 6), (short)(y + 6));
        MoveTo((short)(x + 9), (short)(y + 2)); LineTo((short)(x + 9), (short)(y + 6));
        MoveTo((short)(x + 12), (short)(y + 3)); LineTo((short)(x + 12), (short)(y + 6));
        MoveTo((short)(x + 2), (short)(y + 8)); LineTo((short)(x + 4), (short)(y + 10));
        break;
    case SP_TOOL_ZOOM:
        SetRect(&r, (short)(x + 3), (short)(y + 3), (short)(x + 11), (short)(y + 11));
        color(hi); PaintOval(&r);
        color(fg); FrameOval(&r);
        /* Tiny '+' lens highlight. */
        MoveTo((short)(x + 7), (short)(y + 5)); LineTo((short)(x + 7), (short)(y + 9));
        MoveTo((short)(x + 5), (short)(y + 7)); LineTo((short)(x + 9), (short)(y + 7));
        PenSize(2, 2);
        MoveTo((short)(x + 10), (short)(y + 10)); LineTo((short)(x + 14), (short)(y + 14));
        PenNormal();
        break;
    default: {
        const char *tag = "?";
        switch (tool) {
        case SP_TOOL_SPOT_HEALING:
            /* Classic 1-bit pixel bandage + sparkle cross. */
            color(fg);
            MoveTo((short)(x + 3), (short)(y + 11)); LineTo((short)(x + 10), (short)(y + 4));
            LineTo((short)(x + 13), (short)(y + 7)); LineTo((short)(x + 6), (short)(y + 14));
            LineTo((short)(x + 3), (short)(y + 11));
            MoveTo((short)(x + 7), (short)(y + 7)); LineTo((short)(x + 10), (short)(y + 10));
            /* Small sparkle in top-left. */
            MoveTo((short)(x + 4), (short)(y + 2)); LineTo((short)(x + 4), (short)(y + 6));
            MoveTo((short)(x + 2), (short)(y + 4)); LineTo((short)(x + 6), (short)(y + 4));
            return;
        case SP_TOOL_CLONE_STAMP:
            /* Classic 1-bit rubber stamp: round handle, neck, flat wide base. */
            color(fg);
            SetRect(&r, (short)(x + 5), (short)(y + 2), (short)(x + 11), (short)(y + 7));
            PaintOval(&r);
            boxFill(x + 6, y + 6, 4, 4, fg);
            SetRect(&r, (short)(x + 3), (short)(y + 10), (short)(x + 13), (short)(y + 13));
            PaintRect(&r);
            boxFill(x + 2, y + 13, 12, 2, fg);
            return;
        case SP_TOOL_BLUR_BRUSH:
            /* Classic 1-bit teardrop outline with inner highlight. */
            color(fg);
            MoveTo((short)(x + 8), (short)(y + 2)); LineTo((short)(x + 4), (short)(y + 9));
            MoveTo((short)(x + 8), (short)(y + 2)); LineTo((short)(x + 12), (short)(y + 9));
            SetRect(&r, (short)(x + 4), (short)(y + 7), (short)(x + 13), (short)(y + 15));
            FrameOval(&r);
            MoveTo((short)(x + 8), (short)(y + 3)); LineTo((short)(x + 8), (short)(y + 5));
            color(hi);
            MoveTo((short)(x + 6), (short)(y + 10)); LineTo((short)(x + 6), (short)(y + 12));
            color(fg);
            return;
        case SP_TOOL_DODGE:
            /* Classic 1-bit lollipop: filled disk + diagonal handle. */
            color(fg);
            SetRect(&r, (short)(x + 3), (short)(y + 2), (short)(x + 11), (short)(y + 10));
            PaintOval(&r);
            PenSize(2, 2);
            MoveTo((short)(x + 9), (short)(y + 8)); LineTo((short)(x + 13), (short)(y + 13));
            PenNormal();
            return;
        case SP_TOOL_PEN:
            /* Classic 1-bit fountain pen nib: pointed diamond, slit, breather hole, collar. */
            color(fg);
            MoveTo((short)(x + 8), (short)(y + 2)); LineTo((short)(x + 3), (short)(y + 9));
            LineTo((short)(x + 5), (short)(y + 12)); LineTo((short)(x + 11), (short)(y + 12));
            LineTo((short)(x + 13), (short)(y + 9)); LineTo((short)(x + 8), (short)(y + 2));
            MoveTo((short)(x + 8), (short)(y + 2)); LineTo((short)(x + 8), (short)(y + 8));
            SetRect(&r, (short)(x + 7), (short)(y + 8), (short)(x + 10), (short)(y + 11));
            PaintOval(&r);
            boxFill(x + 4, y + 12, 8, 2, fg);
            return;
        case SP_TOOL_PENCIL:        tag = "Pn"; break;
        case SP_TOOL_HEALING:       tag = "He"; break;
        case SP_TOOL_BURN:          tag = "Bu"; break;
        case SP_TOOL_SPONGE:        tag = "Sg"; break;
        case SP_TOOL_SHARPEN_BRUSH: tag = "Sh"; break;
        case SP_TOOL_SMUDGE:        tag = "Sm"; break;
        case SP_TOOL_BG_ERASER:     tag = "BE"; break;
        case SP_TOOL_MAGIC_ERASER:  tag = "ME"; break;
        case SP_TOOL_COLOR_REPLACE: tag = "CR"; break;
        case SP_TOOL_POLYGON_LASSO: tag = "PL"; break;
        case SP_TOOL_QUICK_SELECT:  tag = "QS"; break;
        case SP_TOOL_PATH_SELECT:   tag = "Pa"; break;
        case SP_TOOL_SHAPE_RECT:
            SetRect(&r, (short)(x + 3), (short)(y + 4), (short)(x + 13), (short)(y + 12));
            color(fg); FrameRect(&r);
            return;
        case SP_TOOL_SHAPE_ELLIPSE:
            SetRect(&r, (short)(x + 3), (short)(y + 4), (short)(x + 13), (short)(y + 12));
            color(fg); FrameOval(&r);
            return;
        case SP_TOOL_SHAPE_POLYGON:
            tag = "Pg"; break;
        case SP_TOOL_SHAPE_LINE:
            color(fg);
            MoveTo((short)(x + 3), (short)(y + 12));
            LineTo((short)(x + 13), (short)(y + 3));
            return;
        default: break;
        }
        font(9, bold, fg);
        label(x + 2, y + 11, (char *)tag);
        break;
    }
    }
}

static void dispose_opt_menus(void)
{
    if (s_grad_menu)   { DeleteMenu(kOptMenuGrad);   DisposeMenu(s_grad_menu);   s_grad_menu = NULL; }
    if (s_weight_menu) { DeleteMenu(kOptMenuWeight); DisposeMenu(s_weight_menu); s_weight_menu = NULL; }
    if (s_align_menu)  { DeleteMenu(kOptMenuAlign);  DisposeMenu(s_align_menu);  s_align_menu = NULL; }
}

void sp_tools_ui_ensure_menus_mac(void)
{
    if (s_grad_menu && GetMenuHandle(kOptMenuGrad) == NULL) InsertMenu(s_grad_menu, -1);
    if (s_weight_menu && GetMenuHandle(kOptMenuWeight) == NULL) InsertMenu(s_weight_menu, -1);
    if (s_align_menu && GetMenuHandle(kOptMenuAlign) == NULL) InsertMenu(s_align_menu, -1);
}

static void build_options_controls(void)
{
    Rect r;
    Str255 t;
    if (!s_opts_win) return;
    KillControls(s_opts_win);
    dispose_opt_menus();
    SetPort(s_opts_win);

    /* Brush / Eraser */
    {
        SpBrushOptLayout bl;
        sp_tools_brush_opt_layout(&bl);
        SetRect(&r, bl.size.slider_x, 8, bl.size.slider_x + bl.size.slider_w, 26);
        s_opt_size = NewControl(s_opts_win, &r, (ConstStr255Param)"\000", false, 8, 1, SP_BRUSH_MAX, SP_CTRL_SLIDER, kRefSize);
        SetRect(&r, bl.hard.slider_x, 8, bl.hard.slider_x + bl.hard.slider_w, 26);
        s_opt_hard = NewControl(s_opts_win, &r, (ConstStr255Param)"\000", false, 80, 0, 100, SP_CTRL_SLIDER, kRefHard);
        SetRect(&r, bl.op.slider_x, 8, bl.op.slider_x + bl.op.slider_w, 26);
        s_opt_opac = NewControl(s_opts_win, &r, (ConstStr255Param)"\000", false, 100, 1, 100, SP_CTRL_SLIDER, kRefOpac);
        SetRect(&r, bl.flow.slider_x, 8, bl.flow.slider_x + bl.flow.slider_w, 26);
        s_opt_flow = NewControl(s_opts_win, &r, (ConstStr255Param)"\000", false, 100, 1, 100, SP_CTRL_SLIDER, kRefFlow);
    }

    /* Marquee / Lasso */
    SetRect(&r, 140, 8, 240, 26);
    s_opt_feather = NewControl(s_opts_win, &r, (ConstStr255Param)"\000", false, 0, 0, 100, SP_CTRL_SLIDER, kRefFeather);
    LabPString(t, "Anti-alias");
    SetRect(&r, 294, 8, 392, 26);
    s_opt_aa = NewControl(s_opts_win, &r, t, false, 1, 0, 1, SP_CTRL_CHECK_BOX, kRefAA);

    /* Magic Wand / Paint Bucket */
    SetRect(&r, 148, 8, 250, 26);
    s_opt_tol = NewControl(s_opts_win, &r, (ConstStr255Param)"\000", false, 32, 0, 255, SP_CTRL_SLIDER, kRefTol);
    LabPString(t, "Contiguous");
    SetRect(&r, 296, 8, 398, 26);
    s_opt_cont = NewControl(s_opts_win, &r, t, false, 1, 0, 1, SP_CTRL_CHECK_BOX, kRefCont);

    /* Gradient */
    s_grad_menu = NewMenu(kOptMenuGrad, (ConstStr255Param)"\000");
    if (s_grad_menu) {
        LabPString(t, "Linear"); AppendMenu(s_grad_menu, t);
        LabPString(t, "Radial"); AppendMenu(s_grad_menu, t);
        LabPString(t, "Angle"); AppendMenu(s_grad_menu, t);
        LabPString(t, "Reflected"); AppendMenu(s_grad_menu, t);
        LabPString(t, "Diamond"); AppendMenu(s_grad_menu, t);
        InsertMenu(s_grad_menu, -1);
    }
    SetRect(&r, 128, 6, 232, 28);
    s_opt_grad = NewControl(s_opts_win, &r, (ConstStr255Param)"\000", false, 0, kOptMenuGrad, 0, SP_CTRL_POPUP_BUTTON, kRefGradShape);
    if (s_opt_grad && s_grad_menu) {
        (void)SetControlData(s_opt_grad, 0, kOptPopupTag, sizeof(MenuHandle), &s_grad_menu);
        SetControlMaximum(s_opt_grad, 5);
        SetControlValue(s_opt_grad, 1);
    }
    LabPString(t, "Reverse");
    SetRect(&r, 244, 8, 322, 26);
    s_opt_grad_rev = NewControl(s_opts_win, &r, t, false, 0, 0, 1, SP_CTRL_CHECK_BOX, kRefGradRev);
    SetRect(&r, 348, 8, 434, 26);
    s_opt_grad_op = NewControl(s_opts_win, &r, (ConstStr255Param)"\000", false, 100, 1, 100, SP_CTRL_SLIDER, kRefGradOpac);

    /* Type */
    SetRect(&r, 118, 8, 190, 26);
    s_opt_type_sz = NewControl(s_opts_win, &r, (ConstStr255Param)"\000", false, 24, 8, 200, SP_CTRL_SLIDER, kRefTypeSize);
    s_weight_menu = NewMenu(kOptMenuWeight, (ConstStr255Param)"\000");
    if (s_weight_menu) {
        LabPString(t, "400"); AppendMenu(s_weight_menu, t);
        LabPString(t, "500"); AppendMenu(s_weight_menu, t);
        LabPString(t, "600"); AppendMenu(s_weight_menu, t);
        LabPString(t, "700"); AppendMenu(s_weight_menu, t);
        InsertMenu(s_weight_menu, -1);
    }
    SetRect(&r, 224, 6, 294, 28);
    s_opt_type_wt = NewControl(s_opts_win, &r, (ConstStr255Param)"\000", false, 0, kOptMenuWeight, 0, SP_CTRL_POPUP_BUTTON, kRefTypeWt);
    if (s_opt_type_wt && s_weight_menu) {
        (void)SetControlData(s_opt_type_wt, 0, kOptPopupTag, sizeof(MenuHandle), &s_weight_menu);
        SetControlMaximum(s_opt_type_wt, 4);
        SetControlValue(s_opt_type_wt, 1);
    }
    s_align_menu = NewMenu(kOptMenuAlign, (ConstStr255Param)"\000");
    if (s_align_menu) {
        LabPString(t, "Left"); AppendMenu(s_align_menu, t);
        LabPString(t, "Center"); AppendMenu(s_align_menu, t);
        LabPString(t, "Right"); AppendMenu(s_align_menu, t);
        InsertMenu(s_align_menu, -1);
    }
    SetRect(&r, 304, 6, 384, 28);
    s_opt_type_al = NewControl(s_opts_win, &r, (ConstStr255Param)"\000", false, 0, kOptMenuAlign, 0, SP_CTRL_POPUP_BUTTON, kRefTypeAlign);
    if (s_opt_type_al && s_align_menu) {
        (void)SetControlData(s_opt_type_al, 0, kOptPopupTag, sizeof(MenuHandle), &s_align_menu);
        SetControlMaximum(s_opt_type_al, 3);
        SetControlValue(s_opt_type_al, 1);
    }
    LabPString(t, "Insert Text...");
    SetRect(&r, 396, 7, 502, 27);
    s_opt_insert_txt = NewControl(s_opts_win, &r, t, false, 0, 0, 1, SP_CTRL_PUSH_BUTTON, kRefInsertTxt);

    /* Crop */
    LabPString(t, "Commit");
    SetRect(&r, 232, 7, 304, 27);
    s_opt_crop_ok = NewControl(s_opts_win, &r, t, false, 0, 0, 1, SP_CTRL_PUSH_BUTTON, kRefCropOk);
    LabPString(t, "Cancel");
    SetRect(&r, 314, 7, 386, 27);
    s_opt_crop_can = NewControl(s_opts_win, &r, t, false, 0, 0, 1, SP_CTRL_PUSH_BUTTON, kRefCropCan);

    /* Move */
    LabPString(t, "Center Layer");
    SetRect(&r, 232, 7, 336, 27);
    s_opt_center = NewControl(s_opts_win, &r, t, false, 0, 0, 1, SP_CTRL_PUSH_BUTTON, kRefCenterLy);

    /* Zoom / Hand */
    LabPString(t, "100%");
    SetRect(&r, 114, 7, 174, 27);
    s_opt_z100 = NewControl(s_opts_win, &r, t, false, 0, 0, 1, SP_CTRL_PUSH_BUTTON, kRefZoom100);
    LabPString(t, "Fit");
    SetRect(&r, 182, 7, 238, 27);
    s_opt_zfit = NewControl(s_opts_win, &r, t, false, 0, 0, 1, SP_CTRL_PUSH_BUTTON, kRefZoomFit);
    LabPString(t, "Zoom In");
    SetRect(&r, 246, 7, 322, 27);
    s_opt_zin = NewControl(s_opts_win, &r, t, false, 0, 0, 1, SP_CTRL_PUSH_BUTTON, kRefZoomIn);
    LabPString(t, "Zoom Out");
    SetRect(&r, 330, 7, 412, 27);
    s_opt_zout = NewControl(s_opts_win, &r, t, false, 0, 0, 1, SP_CTRL_PUSH_BUTTON, kRefZoomOut);
}

int sp_tools_ui_create_mac(const SpLayout *layout)
{
    Rect r;
    Str255 title;
    if (!layout) return 0;
    s_tools_w = 64;
    s_tools_h = 262;
    ensure_group_tools_init();
    SetRect(&r, layout->tools_x, layout->tools_y,
            layout->tools_x + s_tools_w, layout->tools_y + s_tools_h);
    if (CreateNewWindow(kFloatClass, kFloatCloseAttr, &r, &s_tools_win) != 0 || !s_tools_win) {
        return 0;
    }
    LabPString(title, "Tools");
    SetWTitle(s_tools_win, title);
    (void)SetThemeWindowBackground(s_tools_win, 1, true);
    if (layout->tools_default_vis) ShowWindow(s_tools_win);

    s_opts_w = layout->options_w;
    if (s_opts_w < 540) s_opts_w = 540;
    s_opts_h = 34;
    SetRect(&r, layout->options_x, layout->options_y,
            layout->options_x + s_opts_w, layout->options_y + s_opts_h);
    if (CreateNewWindow(kFloatClass, kFloatCloseAttr, &r, &s_opts_win) == 0 && s_opts_win) {
        LabPString(title, "Tool Options");
        SetWTitle(s_opts_win, title);
        (void)SetThemeWindowBackground(s_opts_win, 1, true);
        build_options_controls();
        if (layout->options_default_vis) ShowWindow(s_opts_win);
    }
    return 1;
}

void sp_tools_ui_dispose_mac(void)
{
    if (s_opts_win) {
        KillControls(s_opts_win);
        DisposeWindow(s_opts_win);
        s_opts_win = NULL;
    }
    dispose_opt_menus();
    if (s_tools_win) {
        DisposeWindow(s_tools_win);
        s_tools_win = NULL;
    }
}

void sp_tools_ui_show_tools_mac(int visible)
{
    if (!s_tools_win) return;
    if (visible) { ShowWindow(s_tools_win); BringToFront(s_tools_win); }
    else HideWindow(s_tools_win);
}

void sp_tools_ui_show_options_mac(int visible)
{
    if (!s_opts_win) return;
    if (visible) { ShowWindow(s_opts_win); BringToFront(s_opts_win); }
    else HideWindow(s_opts_win);
}

static void show_ctrl(ControlHandle c, int vis)
{
    if (!c) return;
    if (vis) ShowControl(c);
    else HideControl(c);
}

static int weight_to_idx(int w)
{
    if (w >= 700) return 4;
    if (w >= 600) return 3;
    if (w >= 500) return 2;
    return 1;
}

static void sync_options_visibility(const SpAppState *st)
{
    SpTool t = st->active_tool;
    GrafPtr saved_port;
    RGBColor saved_bg;
    int is_paint = (t == SP_TOOL_BRUSH || t == SP_TOOL_ERASER);
    int is_retouch_size = (t == SP_TOOL_PENCIL || t == SP_TOOL_CLONE_STAMP ||
                           t == SP_TOOL_SPOT_HEALING || t == SP_TOOL_HEALING ||
                           t == SP_TOOL_DODGE || t == SP_TOOL_BURN ||
                           t == SP_TOOL_SPONGE || t == SP_TOOL_BLUR_BRUSH ||
                           t == SP_TOOL_SHARPEN_BRUSH || t == SP_TOOL_SMUDGE ||
                           t == SP_TOOL_BG_ERASER || t == SP_TOOL_COLOR_REPLACE ||
                           t == SP_TOOL_QUICK_SELECT);
    int is_sel = (t == SP_TOOL_MARQUEE_RECT || t == SP_TOOL_MARQUEE_ELLIPSE || t == SP_TOOL_LASSO);
    int is_tol = (t == SP_TOOL_MAGIC_WAND || t == SP_TOOL_BUCKET);
    int is_grad = (t == SP_TOOL_GRADIENT);
    int is_type = (t == SP_TOOL_TYPE);
    int is_crop = (t == SP_TOOL_CROP);
    int is_move = (t == SP_TOOL_MOVE);
    int is_nav = (t == SP_TOOL_ZOOM || t == SP_TOOL_HAND);

    if (!s_opts_win) return;
    GetPort(&saved_port);
    SetPort(s_opts_win);
    theme_bg_push(&saved_bg);

    show_ctrl(s_opt_size, is_paint || is_retouch_size);
    show_ctrl(s_opt_hard, is_paint);
    show_ctrl(s_opt_opac, is_paint);
    show_ctrl(s_opt_flow, is_paint);
    if (is_paint || is_retouch_size) {
        if (s_opt_size) SetControlValue(s_opt_size, (short)st->brush_size);
    }
    if (is_paint) {
        if (s_opt_hard) SetControlValue(s_opt_hard, (short)st->brush_hardness);
        if (s_opt_opac) SetControlValue(s_opt_opac, (short)st->brush_opacity);
        if (s_opt_flow) SetControlValue(s_opt_flow, (short)st->brush_flow);
    }

    show_ctrl(s_opt_feather, is_sel);
    show_ctrl(s_opt_aa, is_sel);
    if (is_sel) {
        if (s_opt_feather) SetControlValue(s_opt_feather, (short)st->marquee_feather);
        if (s_opt_aa) SetControlValue(s_opt_aa, (short)(st->marquee_anti_alias ? 1 : 0));
    }

    show_ctrl(s_opt_tol, is_tol);
    show_ctrl(s_opt_cont, is_tol);
    if (is_tol) {
        if (s_opt_tol) SetControlValue(s_opt_tol, (short)st->wand_tolerance);
        if (s_opt_cont) SetControlValue(s_opt_cont, (short)(st->wand_contiguous ? 1 : 0));
    }

    show_ctrl(s_opt_grad, is_grad);
    show_ctrl(s_opt_grad_rev, is_grad);
    show_ctrl(s_opt_grad_op, is_grad);
    if (is_grad) {
        if (s_opt_grad) SetControlValue(s_opt_grad, (short)(st->gradient_shape + 1));
        if (s_opt_grad_rev) SetControlValue(s_opt_grad_rev, (short)(st->gradient_reverse ? 1 : 0));
        if (s_opt_grad_op) SetControlValue(s_opt_grad_op, (short)st->gradient_opacity);
    }

    show_ctrl(s_opt_type_sz, is_type);
    show_ctrl(s_opt_type_wt, is_type);
    show_ctrl(s_opt_type_al, is_type);
    show_ctrl(s_opt_insert_txt, is_type);
    if (is_type) {
        if (s_opt_type_sz) SetControlValue(s_opt_type_sz, (short)st->type_size);
        if (s_opt_type_wt) SetControlValue(s_opt_type_wt, (short)weight_to_idx(st->type_weight));
        if (s_opt_type_al) SetControlValue(s_opt_type_al, (short)(st->type_align + 1));
    }

    show_ctrl(s_opt_crop_ok, is_crop);
    show_ctrl(s_opt_crop_can, is_crop);
    show_ctrl(s_opt_center, is_move);
    if (is_move && s_opt_center) HiliteControl(s_opt_center, 255);
    show_ctrl(s_opt_z100, is_nav);
    show_ctrl(s_opt_zfit, is_nav);
    show_ctrl(s_opt_zin, is_nav);
    show_ctrl(s_opt_zout, is_nav);
    theme_bg_pop(&saved_bg);
    SetPort(saved_port);
}

void sp_tools_ui_refresh_mac(const SpAppState *st)
{
    Rect r;
    GrafPtr saved;
    GetPort(&saved);
    if (s_tools_win) {
        SetPort(s_tools_win);
        SetRect(&r, 0, 0, (short)s_tools_w, (short)s_tools_h);
        InvalRect(&r);
    }
    if (s_opts_win) {
        if (st) sync_options_visibility(st);
        SetPort(s_opts_win);
        SetRect(&r, 0, 0, (short)s_opts_w, (short)s_opts_h);
        InvalRect(&r);
    }
    SetPort(saved);
}

void sp_tools_ui_paint_tools_mac(const SpAppState *st)
{
    unsigned long bg = LabSurface();
    unsigned long fg = LabText();
    unsigned long sel_bg = labSelection(0);
    unsigned long sel_fg = labSelection(1);
    unsigned long fg_col, bg_col;
    int g;
    if (!s_tools_win || !st) return;

    ensure_group_tools_init();
    if ((int)sp_tool_group_id(st->active_tool) >= 0 &&
        (int)sp_tool_group_id(st->active_tool) < (int)SP_TGROUP_COUNT) {
        s_group_tool[(int)sp_tool_group_id(st->active_tool)] = st->active_tool;
    }

    boxFill(0, 0, s_tools_w, s_tools_h, bg);
    for (g = 0; g < (int)SP_TGROUP_COUNT; ++g) {
        int col = g % 2;
        int row = g / 2;
        int x = kFlyX0 + col * (kFlyCellW + kFlyGap);
        int y = kFlyY0 + row * (kFlyCellH + kFlyGap);
        SpTool slot_tool = s_group_tool[g];
        uint32_t mcnt = sp_tool_group_member_count((SpToolGroup)g);
        int active = (sp_tool_group_id(st->active_tool) == (SpToolGroup)g);
        unsigned long gcol = active ? sel_fg : fg;
        bevel(x, y, kFlyCellW, kFlyCellH, active ? sel_bg : bg, active ? 1 : 0);
        draw_tool_glyph(slot_tool, x + 4, y + 2, gcol, active);
        if (mcnt > 1u) {
            /* Crisp 3x3 bottom-right corner flyout indicator triangle. */
            color(active ? sel_fg : 0x000000u);
            MoveTo((short)(x + kFlyCellW - 4), (short)(y + kFlyCellH - 2));
            LineTo((short)(x + kFlyCellW - 2), (short)(y + kFlyCellH - 2));
            MoveTo((short)(x + kFlyCellW - 3), (short)(y + kFlyCellH - 3));
            LineTo((short)(x + kFlyCellW - 2), (short)(y + kFlyCellH - 3));
            MoveTo((short)(x + kFlyCellW - 2), (short)(y + kFlyCellH - 4));
            LineTo((short)(x + kFlyCellW - 2), (short)(y + kFlyCellH - 4));
        }
    }

    /* Divider before FG/BG color swatches. */
    boxFill(6, kFlySwatchY - 4, s_tools_w - 12, 1, shade);

    bg_col = ((unsigned long)st->bg_rgba[0] << 16) |
             ((unsigned long)st->bg_rgba[1] << 8) |
             (unsigned long)st->bg_rgba[2];
    fg_col = ((unsigned long)st->fg_rgba[0] << 16) |
             ((unsigned long)st->fg_rgba[1] << 8) |
             (unsigned long)st->fg_rgba[2];

    bevel(24, kFlySwatchY + 12, 24, 22, bg_col, 1);
    bevel(10, kFlySwatchY, 24, 22, fg_col, 1);

    color(fg);
    font(9, bold, fg);
    label(40, kFlySwatchY + 9, "X");
    bevel(12, kFlySwatchY + 28, 7, 7, paper, 1);
    bevel(8, kFlySwatchY + 24, 7, 7, 0x000000u, 1);

    ForeColor(blackColor);
    BackColor(whiteColor);
}

void sp_tools_ui_paint_options_mac(const SpAppState *st)
{
    unsigned long bg = LabSurface();
    unsigned long fg = LabText();
    char buf[64], hex[8];
    SpTool t;
    if (!s_opts_win || !st) return;
    t = st->active_tool;
    boxFill(0, 0, s_opts_w, s_opts_h, bg);

    if (t == SP_TOOL_BRUSH || t == SP_TOOL_ERASER) {
        SpBrushOptLayout bl;
        sp_tools_brush_opt_layout(&bl);
        font(9, bold, fg);
        clipped(bl.tool_name_x, 20, bl.tool_name_w, (char *)sp_tool_name(t));
        font(9, normal, fg);
        label(bl.size.label_x, 20, (char *)bl.size.label);
        snprintf(buf, sizeof(buf), "%d", st->brush_size);
        label(bl.size.val_x, 20, buf);
        label(bl.hard.label_x, 20, (char *)bl.hard.label);
        snprintf(buf, sizeof(buf), "%d%%", st->brush_hardness);
        label(bl.hard.val_x, 20, buf);
        label(bl.op.label_x, 20, (char *)bl.op.label);
        snprintf(buf, sizeof(buf), "%d%%", st->brush_opacity);
        label(bl.op.val_x, 20, buf);
        label(bl.flow.label_x, 20, (char *)bl.flow.label);
        snprintf(buf, sizeof(buf), "%d%%", st->brush_flow);
        label(bl.flow.val_x, 20, buf);
    } else {
        font(9, bold, fg);
        clipped(8, 20, 74, (char *)sp_tool_name(t));
        font(9, normal, fg);
    }
    if (t == SP_TOOL_BRUSH || t == SP_TOOL_ERASER) {
        /* Drawn above with shared SpBrushOptLayout coordinates. */
    } else if (t == SP_TOOL_MARQUEE_RECT || t == SP_TOOL_MARQUEE_ELLIPSE || t == SP_TOOL_LASSO) {
        label(88, 20, "Feather");
        snprintf(buf, sizeof(buf), "%d px", st->marquee_feather);
        label(246, 20, buf);
    } else if (t == SP_TOOL_MAGIC_WAND || t == SP_TOOL_BUCKET) {
        label(88, 20, "Tolerance");
        snprintf(buf, sizeof(buf), "%d", st->wand_tolerance);
        label(256, 20, buf);
    } else if (t == SP_TOOL_GRADIENT) {
        label(88, 20, "Style");
        label(330, 20, "Op");
        snprintf(buf, sizeof(buf), "%d%%", st->gradient_opacity);
        label(440, 20, buf);
    } else if (t == SP_TOOL_TYPE) {
        label(88, 20, "Size");
        snprintf(buf, sizeof(buf), "%d", st->type_size);
        label(194, 20, buf);
    } else if (t == SP_TOOL_CROP) {
        if (st->crop_live_active) {
            snprintf(buf, sizeof(buf), "Size: %d x %d px", st->crop_live_w, st->crop_live_h);
        } else {
            snprintf(buf, sizeof(buf), "Drag crop rect on canvas");
        }
        clipped(88, 20, 138, buf);
    } else if (t == SP_TOOL_MOVE) {
        snprintf(buf, sizeof(buf), "Last: %d, %d (drag)", st->move_last_dx, st->move_last_dy);
        clipped(88, 20, 138, buf);
    } else if (t == SP_TOOL_ZOOM || t == SP_TOOL_HAND) {
        snprintf(buf, sizeof(buf), "Zoom: %d%%", st->zoom_pct);
        label(422, 20, buf);
    } else if (t == SP_TOOL_EYEDROPPER) {
        const uint8_t *rgba = st->has_sample ? st->sample_rgba : st->fg_rgba;
        unsigned long col_rgb = ((unsigned long)rgba[0] << 16) |
                                ((unsigned long)rgba[1] << 8) |
                                (unsigned long)rgba[2];
        bevel(90, 9, 18, 16, col_rgb, 1);
        /* bevel(..., 1) leaves RGBForeColor set to paper (white); restore LabText() before clipped(). */
        color(fg);
        sp_color_fmt_hex(rgba, hex);
        if (st->has_sample) {
            snprintf(buf, sizeof(buf), "%s  R %u  G %u  B %u  A %u",
                     hex, (unsigned)rgba[0], (unsigned)rgba[1],
                     (unsigned)rgba[2], (unsigned)rgba[3]);
        } else {
            snprintf(buf, sizeof(buf), "FG %s  R %u  G %u  B %u",
                     hex, (unsigned)rgba[0], (unsigned)rgba[1], (unsigned)rgba[2]);
        }
        clipped(116, 20, s_opts_w - 124, buf);
    } else if (t == SP_TOOL_CLONE_STAMP || t == SP_TOOL_HEALING) {
        if (st->clone_src_set) {
            snprintf(buf, sizeof(buf), "Sz %d  Op %d%%  Src %d,%d",
                     st->brush_size, st->brush_opacity,
                     st->clone_src_x, st->clone_src_y);
        } else {
            snprintf(buf, sizeof(buf), "Sz %d  Op %d%%  Opt-click src",
                     st->brush_size, st->brush_opacity);
        }
        clipped(146, 20, s_opts_w - 162, buf);
    } else if (t == SP_TOOL_DODGE || t == SP_TOOL_BURN) {
        snprintf(buf, sizeof(buf), "Sz %d  Exp %d%%  %s",
                 st->brush_size, st->retouch_strength,
                 sp_retouch_range_name(st->retouch_range));
        clipped(146, 20, s_opts_w - 162, buf);
    } else if (t == SP_TOOL_SPONGE) {
        snprintf(buf, sizeof(buf), "Sz %d  Flow %d%%  %s",
                 st->brush_size, st->brush_flow,
                 sp_sponge_mode_name(st->sponge_mode));
        clipped(146, 20, s_opts_w - 162, buf);
    } else if (t == SP_TOOL_BLUR_BRUSH || t == SP_TOOL_SHARPEN_BRUSH || t == SP_TOOL_SMUDGE) {
        snprintf(buf, sizeof(buf), "Sz %d  Str %d%%",
                 st->brush_size, st->retouch_strength);
        clipped(146, 20, s_opts_w - 162, buf);
    } else if (t == SP_TOOL_BG_ERASER || t == SP_TOOL_COLOR_REPLACE) {
        snprintf(buf, sizeof(buf), "Sz %d  Tol %d  Op %d%%",
                 st->brush_size, st->wand_tolerance, st->brush_opacity);
        clipped(146, 20, s_opts_w - 162, buf);
    } else if (t == SP_TOOL_PENCIL || t == SP_TOOL_SPOT_HEALING) {
        snprintf(buf, sizeof(buf), "Sz %d  Op %d%%",
                 st->brush_size, st->brush_opacity);
        clipped(146, 20, s_opts_w - 162, buf);
    } else if (t == SP_TOOL_MAGIC_ERASER) {
        snprintf(buf, sizeof(buf), "Tol %d  Op %d%%  %s",
                 st->wand_tolerance, st->brush_opacity,
                 st->wand_contiguous ? "Contig" : "All");
        clipped(88, 20, s_opts_w - 104, buf);
    } else if (t == SP_TOOL_POLYGON_LASSO) {
        snprintf(buf, sizeof(buf), "Pts %u  (Dbl-click/Return closes)",
                 (unsigned)st->poly_pt_count);
        clipped(88, 20, s_opts_w - 104, buf);
    } else if (t == SP_TOOL_QUICK_SELECT) {
        snprintf(buf, sizeof(buf), "Sz %d  Drag to select", st->brush_size);
        clipped(146, 20, s_opts_w - 162, buf);
    } else if ((int)t >= (int)SP_TOOL_PENCIL && (int)t < (int)SP_TOOL_ALL_COUNT) {
        SpToolGroup grp = sp_tool_group_id(t);
        snprintf(buf, sizeof(buf), "Group: %s  (Shift+key cycles; Opt-click flyout)",
                 sp_tool_group_name(grp));
        clipped(88, 20, s_opts_w - 104, buf);
    }

    {
        RGBColor saved_bg;
        theme_bg_push(&saved_bg);
        DrawControls(s_opts_win);
        theme_bg_pop(&saved_bg);
    }
}

static void (*s_picker_on_update)(void *user, WindowPtr win) = NULL;
static void  *s_picker_update_user = NULL;

void sp_tools_ui_set_update_cb_mac(void (*on_update)(void *user, WindowPtr win),
                                   void *user)
{
    s_picker_on_update = on_update;
    s_picker_update_user = user;
}

void sp_tools_ui_pick_color_mac(SpAppState *st, const char *prompt, uint8_t io_rgba[4])
{
    uint8_t in_rgb[3];
    uint8_t out_rgb[3];
    ShuiColorPickerCallbacks cb;
    GrafPtr saved;
    if (!st || !io_rgba) return;
    in_rgb[0] = io_rgba[0];
    in_rgb[1] = io_rgba[1];
    in_rgb[2] = io_rgba[2];
    out_rgb[0] = io_rgba[0];
    out_rgb[1] = io_rgba[1];
    out_rgb[2] = io_rgba[2];
    memset(&cb, 0, sizeof(cb));
    cb.user = s_picker_update_user;
    cb.on_update = s_picker_on_update;
    GetPort(&saved);
    sp_state_modal_enter(st);
    if (shui_color_picker_run_mac(prompt ? prompt : "Choose Color",
                                  in_rgb, out_rgb, &cb)) {
        io_rgba[0] = out_rgb[0];
        io_rgba[1] = out_rgb[1];
        io_rgba[2] = out_rgb[2];
        io_rgba[3] = 255u;
    }
    sp_state_modal_exit(st);
    SetPort(saved);
}

static int popup_group_flyout_mac(SpAppState *st, SpToolGroup grp,
                                  int slot_idx, SpTool *out_tool)
{
    uint32_t mcnt = sp_tool_group_member_count(grp);
    MenuHandle mh;
    Str255 pstr;
    Point gpt;
    uint32_t i;
    short active_idx = 1;
    long sel;
    short picked;
    int col = slot_idx % 2;
    int row = slot_idx / 2;

    if (!s_tools_win || !st || mcnt <= 1u || mcnt > 31u) return 0;
    ensure_group_tools_init();
    LabPString(pstr, "");
    mh = NewMenu((short)SHUI_POPUP_FLYOUT_ID, pstr);
    if (!mh) return 0;

    for (i = 0; i < mcnt; ++i) {
        SpTool mt = sp_tool_group_member(grp, i);
        short idx = (short)(i + 1u);
        LabPString(pstr, sp_tool_name(mt));
        AppendMenu(mh, (ConstStr255Param)"\001 ");
        SetMenuItemText(mh, idx, pstr);
        if (mt == s_group_tool[(int)grp]) {
            CheckItem(mh, idx, true);
            active_idx = idx;
        }
    }

    gpt.h = (short)(kFlyX0 + col * (kFlyCellW + kFlyGap) + kFlyCellW);
    gpt.v = (short)(kFlyY0 + row * (kFlyCellH + kFlyGap));
    SetPort(s_tools_win);
    LocalToGlobal(&gpt);

    InsertMenu(mh, -1);
    sp_state_modal_enter(st);
    sel = PopUpMenuSelect(mh, gpt.v, gpt.h, active_idx);
    sp_state_modal_exit(st);
    DeleteMenu((short)SHUI_POPUP_FLYOUT_ID);
    DisposeMenu(mh);

    picked = (short)(sel & 0xFFFF);
    if (picked >= 1 && (uint32_t)picked <= mcnt) {
        SpTool chosen = sp_tool_group_member(grp, (uint32_t)(picked - 1));
        s_group_tool[(int)grp] = chosen;
        if (out_tool) *out_tool = chosen;
        return 1;
    }
    return 0;
}

void sp_tools_ui_click_tools_ex_mac(SpAppState *st, Point local,
                                    unsigned modifiers,
                                    SpToolCmdFn on_cmd, void *user)
{
    SpToolGroup grp = SP_TGROUP_MOVE;
    if (!st) return;
    ensure_group_tools_init();

    if (sp_tools_hit_group_flyout(local.h, local.v, &grp)) {
        uint32_t mcnt = sp_tool_group_member_count(grp);
        int want_flyout = (mcnt > 1u) &&
                          (((modifiers & optionKey) != 0u) ||
                           ((modifiers & 0x1000u) != 0u)); /* controlKey = 0x1000 */
        if (!want_flyout && mcnt > 1u) {
            /* Classic Photoshop press-and-hold (~18 ticks = 300ms) opens flyout. */
            ULONGINT t0 = (ULONGINT)TickCount();
            while (StillDown()) {
                if ((uint32_t)((ULONGINT)TickCount() - t0) >= 18u) {
                    want_flyout = 1;
                    break;
                }
            }
        }
        if (want_flyout) {
            SpTool chosen = s_group_tool[(int)grp];
            if (popup_group_flyout_mac(st, grp, (int)grp, &chosen)) {
                if (on_cmd) on_cmd(user, tool_to_cmd(chosen));
            }
            return;
        }
        if (on_cmd) on_cmd(user, tool_to_cmd(s_group_tool[(int)grp]));
        return;
    }
    if (local.h >= 10 && local.h <= 34 &&
        local.v >= kFlySwatchY && local.v <= kFlySwatchY + 22) {
        sp_tools_ui_pick_color_mac(st, "Foreground Color", st->fg_rgba);
        memcpy(st->brush_rgba, st->fg_rgba, 4);
        sp_tools_ui_refresh_mac(st);
        sp_color_ui_refresh_mac(st);
        return;
    }
    if (local.h >= 24 && local.h <= 48 &&
        local.v >= kFlySwatchY + 12 && local.v <= kFlySwatchY + 34) {
        sp_tools_ui_pick_color_mac(st, "Background Color", st->bg_rgba);
        sp_tools_ui_refresh_mac(st);
        sp_color_ui_refresh_mac(st);
        return;
    }
    if (local.h >= 38 && local.h <= 56 &&
        local.v >= kFlySwatchY - 2 && local.v <= kFlySwatchY + 12) {
        if (on_cmd) on_cmd(user, SP_CMD_SWAP_COLORS);
        return;
    }
    if (local.h >= 8 && local.h <= 22 &&
        local.v >= kFlySwatchY + 24 && local.v <= kFlySwatchY + 38) {
        if (on_cmd) on_cmd(user, SP_CMD_RESET_COLORS);
        return;
    }
}

void sp_tools_ui_click_tools_mac(SpAppState *st, Point local,
                                 SpToolCmdFn on_cmd, void *user)
{
    sp_tools_ui_click_tools_ex_mac(st, local, 0u, on_cmd, user);
}

void sp_tools_ui_click_options_mac(SpAppState *st, Point local,
                                   SpToolCmdFn on_cmd, void *user)
{
    ControlHandle ctrl = NULL;
    RGBColor saved_bg;
    short part;
    long ref;
    if (!s_opts_win || !st) return;
    SetPort(s_opts_win);
    if (FindControl(local, s_opts_win, &ctrl) && ctrl) {
        ref = GetControlReference(ctrl);
        if (ref == kRefGradShape || ref == kRefTypeWt || ref == kRefTypeAlign) {
            sp_tools_ui_ensure_menus_mac();
        }
        theme_bg_push(&saved_bg);
        part = TrackControl(ctrl, local, NULL);
        theme_bg_pop(&saved_bg);
    } else return;
    if (!part) return;
    ref = GetControlReference(ctrl);
    switch (ref) {
    case kRefSize:
        st->brush_size = (int)GetControlValue(ctrl);
        break;
    case kRefHard:
        st->brush_hardness = (int)GetControlValue(ctrl);
        break;
    case kRefOpac:
        st->brush_opacity = (int)GetControlValue(ctrl);
        break;
    case kRefFlow:
        st->brush_flow = (int)GetControlValue(ctrl);
        break;
    case kRefFeather:
        st->marquee_feather = (int)GetControlValue(ctrl);
        break;
    case kRefAA:
        st->marquee_anti_alias = !st->marquee_anti_alias;
        theme_bg_push(&saved_bg);
        SetControlValue(ctrl, (short)(st->marquee_anti_alias ? 1 : 0));
        theme_bg_pop(&saved_bg);
        break;
    case kRefTol:
        st->wand_tolerance = (int)GetControlValue(ctrl);
        break;
    case kRefCont:
        st->wand_contiguous = !st->wand_contiguous;
        theme_bg_push(&saved_bg);
        SetControlValue(ctrl, (short)(st->wand_contiguous ? 1 : 0));
        theme_bg_pop(&saved_bg);
        break;
    case kRefGradShape:
        st->gradient_shape = (int)GetControlValue(ctrl) - 1;
        if (st->gradient_shape < 0) st->gradient_shape = 0;
        if (st->gradient_shape > 4) st->gradient_shape = 4;
        break;
    case kRefGradRev:
        st->gradient_reverse = !st->gradient_reverse;
        theme_bg_push(&saved_bg);
        SetControlValue(ctrl, (short)(st->gradient_reverse ? 1 : 0));
        theme_bg_pop(&saved_bg);
        break;
    case kRefGradOpac:
        st->gradient_opacity = (int)GetControlValue(ctrl);
        break;
    case kRefTypeSize:
        st->type_size = (int)GetControlValue(ctrl);
        break;
    case kRefTypeWt: {
        static const int kWts[4] = {400, 500, 600, 700};
        int wi = (int)GetControlValue(ctrl) - 1;
        if (wi < 0) wi = 0;
        if (wi > 3) wi = 3;
        st->type_weight = kWts[wi];
        break;
    }
    case kRefTypeAlign:
        st->type_align = (int)GetControlValue(ctrl) - 1;
        if (st->type_align < 0) st->type_align = 0;
        if (st->type_align > 2) st->type_align = 2;
        break;
    case kRefInsertTxt:
        if (on_cmd) on_cmd(user, SP_OPT_CMD_INSERT_TEXT);
        return;
    case kRefCropOk:
        if (on_cmd) on_cmd(user, SP_OPT_CMD_CROP_COMMIT);
        return;
    case kRefCropCan:
        if (on_cmd) on_cmd(user, SP_OPT_CMD_CROP_CANCEL);
        return;
    case kRefCenterLy:
        if (on_cmd) on_cmd(user, SP_OPT_CMD_CENTER_LAYER);
        return;
    case kRefZoom100:
        if (on_cmd) on_cmd(user, SP_CMD_ZOOM_ACTUAL);
        return;
    case kRefZoomFit:
        if (on_cmd) on_cmd(user, SP_CMD_ZOOM_FIT);
        return;
    case kRefZoomIn:
        if (on_cmd) on_cmd(user, SP_CMD_ZOOM_IN);
        return;
    case kRefZoomOut:
        if (on_cmd) on_cmd(user, SP_CMD_ZOOM_OUT);
        return;
    default:
        break;
    }
    sp_tools_ui_refresh_mac(st);
}

#endif /* !SP_HOST_TEST */
