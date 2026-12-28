#include "sp_colorbal.h"
#include "sp_dialog.h"

#include <stdio.h>
#include <string.h>

static const char *const kCbKeys[SP_COLORBAL_TONE_COUNT] = {
    "shadows", "midtones", "highlights"
};

static const char *const kCbLabels[SP_COLORBAL_TONE_COUNT] = {
    "Shadows", "Midtones", "Highlights"
};

const char *sp_colorbal_tone_key(int tone)
{
    if (tone < 0 || tone >= SP_COLORBAL_TONE_COUNT) return kCbKeys[1];
    return kCbKeys[tone];
}

const char *sp_colorbal_tone_label(int tone)
{
    if (tone < 0 || tone >= SP_COLORBAL_TONE_COUNT) return kCbLabels[1];
    return kCbLabels[tone];
}

void sp_colorbal_init(SpColorBalModel *m)
{
    if (!m) return;
    memset(m, 0, sizeof(*m));
    m->active_tone = SP_COLORBAL_MIDTONES;
    m->preserve_luminosity = 1; /* matches adjust.rs default */
    m->preview_enabled = 1;
}

void sp_colorbal_reset_tone(SpColorBalModel *m, int tone)
{
    if (!m || tone < 0 || tone >= SP_COLORBAL_TONE_COUNT) return;
    m->tones[tone][0] = 0;
    m->tones[tone][1] = 0;
    m->tones[tone][2] = 0;
}

void sp_colorbal_reset_all(SpColorBalModel *m)
{
    int t;
    if (!m) return;
    for (t = 0; t < SP_COLORBAL_TONE_COUNT; ++t) {
        sp_colorbal_reset_tone(m, t);
    }
    m->preserve_luminosity = 1;
}

void sp_colorbal_clamp_tone(int vals[3])
{
    int i;
    if (!vals) return;
    for (i = 0; i < 3; ++i) {
        if (vals[i] < -100) vals[i] = -100;
        if (vals[i] > 100)  vals[i] = 100;
    }
}

/* --- Exact JSON encoding matching engine/src/adjust.rs (zero %f/%g/%llu) --- */

static void fmt_signed_i32(char buf[24], int v)
{
    if (v < 0) {
        char tmp[24];
        size_t n = sp_fmt_u64(tmp, (uint64_t)(-(int64_t)v));
        if (n > 22u) n = 22u;
        buf[0] = '-';
        memcpy(buf + 1, tmp, n);
        buf[n + 1u] = '\0';
    } else {
        sp_fmt_u64(buf, (uint64_t)v);
    }
}

static int fmt_vec3(const int raw[3], char *out, size_t cap)
{
    int v[3] = {raw[0], raw[1], raw[2]};
    char b0[24], b1[24], b2[24];
    int n;
    sp_colorbal_clamp_tone(v);
    fmt_signed_i32(b0, v[0]);
    fmt_signed_i32(b1, v[1]);
    fmt_signed_i32(b2, v[2]);
    n = snprintf(out, cap, "[%s,%s,%s]", b0, b1, b2);
    return (n > 0 && (size_t)n < cap) ? n : -1;
}

int sp_colorbal_encode_params_json(const SpColorBalModel *m, char *out, size_t cap)
{
    char sbuf[48], mbuf[48], hbuf[48];
    int n;
    if (!m || !out || cap < 96u) return -1;
    if (fmt_vec3(m->tones[0], sbuf, sizeof(sbuf)) < 0 ||
        fmt_vec3(m->tones[1], mbuf, sizeof(mbuf)) < 0 ||
        fmt_vec3(m->tones[2], hbuf, sizeof(hbuf)) < 0) {
        return -1;
    }
    n = snprintf(out, cap,
                 "{\"shadows\":%s,\"midtones\":%s,\"highlights\":%s,\"preserveLuminosity\":%s}",
                 sbuf, mbuf, hbuf, m->preserve_luminosity ? "true" : "false");
    return (n > 0 && (size_t)n < cap) ? n : -1;
}

int sp_colorbal_encode_exec_json(const SpColorBalModel *m, char *out, size_t cap)
{
    char pbuf[256];
    int plen, n;
    if (!m || !out || cap < 128u) return -1;
    plen = sp_colorbal_encode_params_json(m, pbuf, sizeof(pbuf));
    if (plen < 0) return -1;
    n = snprintf(out, cap, "{\"cmd\":\"image.adjustments.colorBalance\",\"params\":%s}", pbuf);
    return (n > 0 && (size_t)n < cap) ? n : -1;
}

int sp_colorbal_encode_preview_json(const SpColorBalModel *m, char *out, size_t cap)
{
    char pbuf[256];
    int plen, n;
    if (!m || !out || cap < 160u) return -1;
    plen = sp_colorbal_encode_params_json(m, pbuf, sizeof(pbuf));
    if (plen < 0) return -1;
    n = snprintf(out, cap,
                 "{\"cmd\":\"preview.set\",\"params\":{\"cmd\":\"image.adjustments.colorBalance\",\"params\":%s}}",
                 pbuf);
    return (n > 0 && (size_t)n < cap) ? n : -1;
}

/* --- Classic Mac OS 9 QuickDraw Color Balance modal dialog (360 x 268) --- */

#if !defined(SP_HOST_TEST)
#include "LabKit.h"
#include "LabSave.h"
#include "Platinum.h"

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
    kCbModalClass      = 4u,
    kCbDefaultTag      = 'dflt',
    /* kControlRadioButtonProc (Appearance Manager CDEF 23 beside 368/369). */
    kCbCtrlRadioButton = 370
};

typedef struct {
    WindowPtr win;
    SpColorBalModel *model;
    const SpColorBalCallbacks *cb;
    ControlHandle rad_tone[SP_COLORBAL_TONE_COUNT];
    ControlHandle sl_axis[3];
    ControlHandle chk_preserve;
    ControlHandle chk_preview;
    ControlHandle btn_reset;
    ControlHandle btn_cancel;
    ControlHandle btn_ok;
    int dirty_preview;
    ULONGINT dirty_ticks;
    int preview_sent;
} SpColorBalUi;

static SpColorBalUi *s_live_cb = NULL;

static void cb_sync_controls(SpColorBalUi *ui)
{
    GrafPtr saved_port;
    RGBColor saved_bg;
    int t = ui->model->active_tone;
    int i;
    if (!ui->win) return;
    if (t < 0 || t >= SP_COLORBAL_TONE_COUNT) t = SP_COLORBAL_MIDTONES;
    GetPort(&saved_port);
    SetPort(ui->win);
    theme_bg_push(&saved_bg);
    for (i = 0; i < SP_COLORBAL_TONE_COUNT; ++i) {
        if (ui->rad_tone[i]) SetControlValue(ui->rad_tone[i], (short)(i == t ? 1 : 0));
    }
    for (i = 0; i < 3; ++i) {
        if (ui->sl_axis[i]) SetControlValue(ui->sl_axis[i], (short)(ui->model->tones[t][i] + 100));
    }
    if (ui->chk_preserve) SetControlValue(ui->chk_preserve, (short)(ui->model->preserve_luminosity ? 1 : 0));
    if (ui->chk_preview)  SetControlValue(ui->chk_preview,  (short)(ui->model->preview_enabled ? 1 : 0));
    theme_bg_pop(&saved_bg);
    SetPort(saved_port);
}

static void cb_read_slider(SpColorBalUi *ui, ControlHandle ctrl)
{
    int idx = (int)GetControlReference(ctrl) - 4;
    int t = ui->model->active_tone;
    if (idx < 0 || idx > 2) return;
    if (t < 0 || t >= SP_COLORBAL_TONE_COUNT) t = SP_COLORBAL_MIDTONES;
    ui->model->tones[t][idx] = (int)GetControlValue(ctrl) - 100;
    sp_colorbal_clamp_tone(ui->model->tones[t]);
}

static void cb_paint_readouts(SpColorBalUi *ui)
{
    unsigned long bg = LabSurface();
    unsigned long fg = LabText();
    int t = ui->model->active_tone;
    int i;
    if (t < 0 || t >= SP_COLORBAL_TONE_COUNT) t = SP_COLORBAL_MIDTONES;
    boxFill(312, 88, 40, 92, bg);
    font(9, normal, fg);
    for (i = 0; i < 3; ++i) {
        char buf[24];
        fmt_signed_i32(buf, ui->model->tones[t][i]);
        label(316, 105 + i * 32, buf);
    }
    ForeColor(blackColor);
    BackColor(whiteColor);
}

static void cb_swatch_dot(int x, int y, unsigned long rgb)
{
    Rect r;
    SetRect(&r, (short)x, (short)y, (short)(x + 7), (short)(y + 7));
    color(rgb);
    PaintRect(&r);
    ForeColor(blackColor);
    FrameRect(&r);
}

static void cb_paint(SpColorBalUi *ui)
{
    unsigned long bg = LabSurface();
    unsigned long fg = LabText();
    boxFill(0, 0, SP_COLORBAL_DLG_W, SP_COLORBAL_DLG_H, bg);
    font(11, bold, fg);
    label(14, 21, "Color Balance");
    boxFill(10, 29, SP_COLORBAL_DLG_W - 20, 1, shade);

    font(9, normal, fg);
    label(14, 48, "Tone Balance:");

    /* Colored bipolar axis dots + labels */
    cb_swatch_dot(12, 98, 0x00AAAAu); label(23, 105, "Cyan");
    label(258, 105, "Red");           cb_swatch_dot(294, 98, 0xDD2222u);

    cb_swatch_dot(12, 130, 0xBB22BBu); label(23, 137, "Mag.");
    label(258, 137, "Green");          cb_swatch_dot(294, 130, 0x229933u);

    cb_swatch_dot(12, 162, 0xCCAA00u); label(23, 169, "Yellow");
    label(258, 169, "Blue");           cb_swatch_dot(294, 162, 0x2255DDu);

    cb_paint_readouts(ui);
    boxFill(10, 218, SP_COLORBAL_DLG_W - 20, 1, shade);
    {
        RGBColor saved_bg;
        theme_bg_push(&saved_bg);
        DrawControls(ui->win);
        theme_bg_pop(&saved_bg);
    }
}

static pascal void cb_slider_action(ControlHandle ctrl, short part)
{
    SpColorBalUi *ui = s_live_cb;
    (void)part;
    if (!ui || !ctrl) return;
    cb_read_slider(ui, ctrl);
    SetPort(ui->win);
    cb_paint_readouts(ui);
    theme_bg_apply();
    ui->dirty_preview = 1;
    ui->dirty_ticks = TickCount();
}

static void cb_flush_preview(SpColorBalUi *ui)
{
    char pjson[384];
    int len;
    if (!ui->cb) return;
    if (!ui->model->preview_enabled) {
        if (ui->preview_sent && ui->cb->on_preview_clear) {
            ui->cb->on_preview_clear(ui->cb->user);
            ui->preview_sent = 0;
        }
        ui->dirty_preview = 0;
        return;
    }
    if (!ui->cb->on_preview_set) { ui->dirty_preview = 0; return; }
    len = sp_colorbal_encode_preview_json(ui->model, pjson, sizeof(pjson));
    if (len > 0) {
        ui->cb->on_preview_set(ui->cb->user, pjson, (uint32_t)len);
        ui->preview_sent = 1;
    }
    ui->dirty_preview = 0;
}

int sp_colorbal_run_modal(SpColorBalModel *m, SpAppState *st,
                          const SpColorBalCallbacks *cb)
{
    SpColorBalUi ui;
    Rect screen, r;
    Str255 t;
    Boolean is_def = true;
    GrafPtr saved_port;
    ControlActionUPP sl_upp;
    EventRecord ev;
    int i, done = 0, accepted = 0;

    if (!m || !st) return 0;
    memset(&ui, 0, sizeof(ui));
    ui.model = m;
    ui.cb = cb;

    screen = qd.screenBits.bounds;
    SetRect(&r,
            (short)((screen.right - SP_COLORBAL_DLG_W) / 2),
            (short)((screen.bottom - SP_COLORBAL_DLG_H + 24) / 2),
            (short)((screen.right + SP_COLORBAL_DLG_W) / 2),
            (short)((screen.bottom + SP_COLORBAL_DLG_H + 24) / 2));
    if (r.top < 42) OffsetRect(&r, 0, (short)(42 - r.top));

    GetPort(&saved_port);
    sp_state_modal_enter(st);
    if (CreateNewWindow(kCbModalClass, 0u, &r, &ui.win) != 0 || !ui.win) {
        sp_state_modal_exit(st);
        SetPort(saved_port);
        return 0;
    }
    LabPString(t, "Color Balance");
    SetWTitle(ui.win, t);
    (void)SetThemeWindowBackground(ui.win, 1, true);
    SetPort(ui.win);

    for (i = 0; i < SP_COLORBAL_TONE_COUNT; ++i) {
        LabPString(t, kCbLabels[i]);
        SetRect(&r, (short)(14 + i * 110), 56, (short)(114 + i * 110), 74);
        ui.rad_tone[i] = NewControl(ui.win, &r, t, true,
                                    (short)(i == m->active_tone ? 1 : 0),
                                    0, 1, kCbCtrlRadioButton, (long)(1 + i));
    }
    for (i = 0; i < 3; ++i) {
        SetRect(&r, 68, (short)(92 + i * 32), 248, (short)(110 + i * 32));
        ui.sl_axis[i] = NewControl(ui.win, &r, (ConstStr255Param)"\000", true,
                                   100, 0, 200, SP_CTRL_SLIDER, (long)(4 + i));
    }

    LabPString(t, "Preserve Luminosity");
    SetRect(&r, 14, 186, 188, 206);
    ui.chk_preserve = NewControl(ui.win, &r, t, true,
                                 (short)(m->preserve_luminosity ? 1 : 0), 0, 1, SP_CTRL_CHECK_BOX, 7);

    LabPString(t, "Preview");
    SetRect(&r, 14, 230, 86, 250);
    ui.chk_preview = NewControl(ui.win, &r, t, true,
                                (short)(m->preview_enabled ? 1 : 0), 0, 1, SP_CTRL_CHECK_BOX, 10);
    LabPString(t, "Reset");
    SetRect(&r, 140, 228, 196, 250);
    ui.btn_reset = NewControl(ui.win, &r, t, true, 0, 0, 1, SP_CTRL_PUSH_BUTTON, 11);
    LabPString(t, "Cancel");
    SetRect(&r, 210, 228, 274, 250);
    ui.btn_cancel = NewControl(ui.win, &r, t, true, 0, 0, 1, SP_CTRL_PUSH_BUTTON, 12);
    LabPString(t, "OK");
    SetRect(&r, 284, 228, 346, 250);
    ui.btn_ok = NewControl(ui.win, &r, t, true, 0, 0, 1, SP_CTRL_PUSH_BUTTON, 13);
    if (ui.btn_ok) {
        (void)SetControlData(ui.btn_ok, 0, kCbDefaultTag, sizeof(Boolean), &is_def);
    }

    cb_sync_controls(&ui);
    ShowWindow(ui.win);
    SelectWindow(ui.win);
    s_live_cb = &ui;
    sl_upp = NewControlActionUPP(cb_slider_action);

    while (!done) {
        unsigned delay = 4u;
        if (ui.dirty_preview && (uint32_t)(TickCount() - ui.dirty_ticks) >= 6u) {
            cb_flush_preview(&ui);
        }
        if (cb && cb->on_cooperative_idle) {
            delay = cb->on_cooperative_idle(cb->user);
            if (delay == 0 || delay > 15u) delay = 2u;
        }
        if (!WaitNextEvent(everyEvent, &ev, delay, NULL)) continue;
        if (ev.what == updateEvt) {
            WindowPtr uw = (WindowPtr)ev.message;
            if (uw == ui.win) {
                SetPort(ui.win);
                BeginUpdate(ui.win);
                cb_paint(&ui);
                EndUpdate(ui.win);
            } else if (uw && cb && cb->on_update) {
                cb->on_update(cb->user, uw);
            }
        } else if (ev.what == keyDown || ev.what == autoKey) {
            int ch = ev.message & 0xFF;
            if (ch == 13 || ch == 3) { accepted = 1; done = 1; }
            else if (ch == 27 || ((ev.modifiers & cmdKey) && ch == '.')) { accepted = 0; done = 1; }
        } else if (ev.what == mouseDown) {
            WindowPtr hit = NULL;
            short part = FindWindow(ev.where, &hit);
            if (hit != ui.win) continue;
            if (part == inDrag) {
                Rect dr = screen;
                dr.top += 20;
                DragWindow(ui.win, ev.where, &dr);
            } else if (part == inGoAway) {
                if (TrackGoAway(ui.win, ev.where)) { accepted = 0; done = 1; }
            } else if (part == inContent) {
                Point local = ev.where;
                ControlHandle ctrl = NULL;
                SetPort(ui.win);
                GlobalToLocal(&local);
                if (FindControl(local, ui.win, &ctrl) && ctrl) {
                    long ref = GetControlReference(ctrl);
                    ControlActionUPP use_upp = (ref >= 4 && ref <= 6) ? sl_upp : NULL;
                    RGBColor saved_bg;
                    short cpart;
                    theme_bg_push(&saved_bg);
                    cpart = TrackControl(ctrl, local, use_upp);
                    theme_bg_pop(&saved_bg);
                    if (ref >= 1 && ref <= 3 && cpart) {
                        m->active_tone = (int)(ref - 1);
                        cb_sync_controls(&ui);
                        cb_paint_readouts(&ui);
                    } else if (ref >= 4 && ref <= 6) {
                        cb_read_slider(&ui, ctrl);
                        cb_sync_controls(&ui);
                        cb_paint_readouts(&ui);
                        ui.dirty_preview = 1;
                        ui.dirty_ticks = TickCount();
                    } else if (ref == 7 && cpart) {
                        m->preserve_luminosity = !m->preserve_luminosity;
                        theme_bg_push(&saved_bg);
                        SetControlValue(ctrl, (short)(m->preserve_luminosity ? 1 : 0));
                        theme_bg_pop(&saved_bg);
                        ui.dirty_preview = 1;
                        ui.dirty_ticks = TickCount();
                    } else if (ref == 10 && cpart) {
                        m->preview_enabled = !m->preview_enabled;
                        theme_bg_push(&saved_bg);
                        SetControlValue(ctrl, (short)(m->preview_enabled ? 1 : 0));
                        theme_bg_pop(&saved_bg);
                        cb_flush_preview(&ui);
                    } else if (ref == 11 && cpart) {
                        sp_colorbal_reset_tone(m, m->active_tone);
                        cb_sync_controls(&ui);
                        cb_paint_readouts(&ui);
                        ui.dirty_preview = 1;
                        ui.dirty_ticks = TickCount();
                    } else if (ref == 12 && cpart) {
                        accepted = 0; done = 1;
                    } else if (ref == 13 && cpart) {
                        accepted = 1; done = 1;
                    }
                }
            }
        }
    }

    s_live_cb = NULL;
    if (sl_upp) DisposeControlActionUPP(sl_upp);
    /* Only clear preview on Cancel/close; OK commits via record_edit which clears preview. */
    if (!accepted && ui.preview_sent && cb && cb->on_preview_clear) {
        cb->on_preview_clear(cb->user);
    }
    KillControls(ui.win);
    DisposeWindow(ui.win);
    sp_state_modal_exit(st);
    SetPort(saved_port);
    if (cb && cb->on_update) {
        EventRecord uev;
        int guard = 0;
        while (guard++ < 16 && GetNextEvent(updateMask, &uev)) {
            WindowPtr uw = (WindowPtr)uev.message;
            if (uw) cb->on_update(cb->user, uw);
        }
        SetPort(saved_port);
    }
    return accepted;
}

#endif /* !SP_HOST_TEST */
