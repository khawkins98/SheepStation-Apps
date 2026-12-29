/*
 * BounceRust 1.1: Standalone Classic Mac OS 9 60 Hz shell.
 *
 * Uses SheepHybridMac + SheepHybridCanvas + Hybrid 1.1 surface/diagnostics
 * ops with zero SheepKit/LabKit dependency.
 */
#include "SheepHybridCanvas.h"
#include "SheepHybridMac.h"

#include <Multiverse.h>
#include <stdio.h>
#include <string.h>

enum {
    kWinW = 360,
    kWinH = 300,
    kCanvasW = 320,
    kCanvasH = 240,
    kCanvasX = 20,
    kCanvasY = 16,
    kStatusY = 278,
    kDocHandle = 1,
    kAppleMenuID = 128,
    kFileMenuID = 129,
    kQuitItem = 1
};

enum {
    kStateInit = 0,
    kStateOpening = 1,
    kStateSurfaceOpen = 2,
    kStateRunning = 3,
    kStateError = 4
};

static SheepHybridSession s_hybrid;
static SheepHybridCanvas s_canvas;
static WindowPtr s_win = NULL;
static int s_state = kStateInit;
static int s_done = 0;
static uint32_t s_surface_gen = 0u;
static uint32_t s_start_ticks = 0u;
static uint32_t s_last_click_x = 0u;
static uint32_t s_last_click_y = 0u;
static int s_click_pending = 0;
static char s_status[128];

static const Rect s_canvas_rect = {
    kCanvasY,
    kCanvasX,
    kCanvasY + kCanvasH,
    kCanvasX + kCanvasW
};

static const Rect s_status_rect = {
    kStatusY - 14,
    0,
    kWinH,
    kWinW
};

static void set_c_to_p(const char *src, Str255 dst)
{
    size_t n = src ? strlen(src) : 0u;
    if (n > 255u) {
        n = 255u;
    }
    dst[0] = (unsigned char)n;
    if (n > 0u) {
        memcpy(dst + 1, src, n);
    }
}

static void enter_error(const char *fallback)
{
    char diag[SH_MAX_DIAG_ERR_BYTES];
    uint32_t diag_len = 0u;
    uint16_t diag_code = 0u;

    memset(diag, 0, sizeof(diag));
    if (s_hybrid.proto_minor >= SH_PROTO_V11_MINOR &&
        s_hybrid.boot_epoch != 0u &&
        SheepHybridGetLastError(
            &s_hybrid, SheepHybridMacTransport(),
            diag, sizeof(diag), &diag_len, &diag_code) &&
        diag_len > 0u) {
        snprintf(s_status, sizeof(s_status), "Err %u: %.96s", (unsigned)diag_code, diag);
    } else {
        snprintf(s_status, sizeof(s_status), "%s", fallback ? fallback : "Hybrid error");
    }
    s_state = kStateError;
    if (s_win) {
        GrafPtr saved;
        GetPort(&saved);
        SetPort((GrafPtr)s_win);
        InvalRect(&s_win->portRect);
        SetPort(saved);
    }
}

static void draw_window(void)
{
    Rect frame = s_canvas_rect;
    Str255 pstr;
    GrafPtr saved;

    if (!s_win) {
        return;
    }
    GetPort(&saved);
    SetPort((GrafPtr)s_win);

    EraseRect(&s_win->portRect);

    frame.left -= 1;
    frame.top -= 1;
    frame.right += 1;
    frame.bottom += 1;
    ForeColor(blackColor);
    BackColor(whiteColor);
    FrameRect(&frame);

    if (s_state == kStateRunning && s_canvas.gworld) {
        (void)SheepHybridCanvasBlit(&s_canvas, (GrafPtr)s_win, &s_canvas_rect);
    } else {
        Rect fill = s_canvas_rect;
        RGBColor bg;
        bg.red = 0xE8E8;
        bg.green = 0xEAEA;
        bg.blue = 0xEFEF;
        RGBForeColor(&bg);
        PaintRect(&fill);
        ForeColor(blackColor);
        MoveTo(kCanvasX + 20, kCanvasY + 118);
        set_c_to_p(s_status[0] ? s_status : "Starting BounceRust 1.1...", pstr);
        DrawString(pstr);
    }

    EraseRect(&s_status_rect);
    TextFont(systemFont);
    TextSize(10);
    MoveTo(kCanvasX, kStatusY);
    set_c_to_p(s_status, pstr);
    DrawString(pstr);

    SetPort(saved);
}

static void step_hybrid(void)
{
    const SheepHybridTransport *tr = SheepHybridMacTransport();

    if (s_state == kStateInit) {
        uint16_t caps = SH_CAP_DISCOVERY | SH_CAP_PKG_STREAM | SH_CAP_SHM_SURFACE;
        snprintf(s_status, sizeof(s_status), "Discovering Hybrid 1.1...");
        if (!SheepHybridDiscover(&s_hybrid, tr, caps)) {
            enter_error(s_hybrid.detail_str[0] ? s_hybrid.detail_str : "Hybrid 1.1 runtime required");
            return;
        }
        if (!SheepHybridOpen(&s_hybrid, tr, SH_FEAT_SURFACE)) {
            enter_error(s_hybrid.detail_str[0] ? s_hybrid.detail_str : "Package open failed");
            return;
        }
        s_state = kStateOpening;
        snprintf(s_status, sizeof(s_status), "Loading Rust Wasm module...");
        if (s_win) {
            GrafPtr saved;
            GetPort(&saved);
            SetPort((GrafPtr)s_win);
            InvalRect(&s_win->portRect);
            SetPort(saved);
        }
        return;
    }

    if (s_state == kStateOpening) {
        (void)SheepHybridStep(&s_hybrid, tr);
        if (s_hybrid.state == SH_STATE_READY) {
            s_state = kStateSurfaceOpen;
        } else if (s_hybrid.state == SH_STATE_FAILED) {
            enter_error(s_hybrid.detail_str[0] ? s_hybrid.detail_str : "Module load failed");
        }
        return;
    }

    if (s_state == kStateSurfaceOpen) {
        if (!SheepHybridSurfaceOpen(&s_hybrid, tr, kCanvasW, kCanvasH, &s_surface_gen)) {
            enter_error("SURFACE_OPEN rejected");
            return;
        }
        s_canvas.surface_gen = s_surface_gen;
        s_start_ticks = (uint32_t)TickCount();
        s_state = kStateRunning;
        snprintf(s_status, sizeof(s_status), "BounceRust 1.1 | Click canvas to steer");
        if (s_win) {
            GrafPtr saved;
            GetPort(&saved);
            SetPort((GrafPtr)s_win);
            InvalRect(&s_status_rect);
            SetPort(saved);
        }
        return;
    }

    if (s_state == kStateRunning) {
        uint32_t now = (uint32_t)TickCount();
        uint32_t ts_ms = (uint32_t)((now - s_start_ticks) * 50u / 3u);
        uint32_t arg0 = s_click_pending ? s_last_click_x : 0u;
        uint32_t arg1 = s_click_pending ? s_last_click_y : 0u;
        uint32_t req_id = 0u;
        int updated = 0;

        s_click_pending = 0;
        if (!SheepHybridSurfaceRender(
                &s_hybrid, tr, kDocHandle, s_surface_gen, arg0, arg1, ts_ms, &req_id)) {
            enter_error("SURFACE_RENDER failed");
            return;
        }
        if (!SheepHybridCanvasAcquireAndBlit(
                &s_canvas, &s_hybrid, tr, (GrafPtr)s_win, &s_canvas_rect, &updated)) {
            enter_error("SURFACE_ACQUIRE failed");
            return;
        }
        (void)updated;
    }
}

static void handle_menu(long menu_res)
{
    short menu_id = (short)((menu_res >> 16) & 0xFFFF);
    short item = (short)(menu_res & 0xFFFF);
    if (menu_id == kFileMenuID && item == kQuitItem) {
        s_done = 1;
    }
    HiliteMenu(0);
}

static void handle_event(const EventRecord *ev)
{
    WindowPtr which = NULL;
    short part;

    switch (ev->what) {
        case mouseDown:
            part = FindWindow(ev->where, &which);
            if (part == inMenuBar) {
                handle_menu(MenuSelect(ev->where));
            } else if (part == inDrag && which == s_win) {
                Rect limit = qd.screenBits.bounds;
                DragWindow(which, ev->where, &limit);
            } else if (part == inGoAway && which == s_win) {
                if (TrackGoAway(which, ev->where)) {
                    s_done = 1;
                }
            } else if (part == inContent && which == s_win) {
                Point local = ev->where;
                GrafPtr saved;
                GetPort(&saved);
                SetPort((GrafPtr)s_win);
                GlobalToLocal(&local);
                SetPort(saved);
                if (PtInRect(local, &s_canvas_rect)) {
                    s_last_click_x = (uint32_t)(local.h - s_canvas_rect.left);
                    s_last_click_y = (uint32_t)(local.v - s_canvas_rect.top);
                    s_click_pending = 1;
                }
            }
            break;
        case keyDown:
        case autoKey:
            if ((ev->modifiers & cmdKey) != 0) {
                char ch = (char)(ev->message & charCodeMask);
                if (ch == 'q' || ch == 'Q') {
                    s_done = 1;
                }
            }
            break;
        case updateEvt:
            if ((WindowPtr)ev->message == s_win) {
                BeginUpdate(s_win);
                draw_window();
                EndUpdate(s_win);
            }
            break;
        default:
            break;
    }
}

static void setup_menus(void)
{
    MenuHandle apple_m = NewMenu(kAppleMenuID, (ConstStr255Param)"\p\024");
    MenuHandle file_m = NewMenu(kFileMenuID, (ConstStr255Param)"\pFile");
    if (apple_m) {
        InsertMenu(apple_m, 0);
    }
    if (file_m) {
        AppendMenu(file_m, (ConstStr255Param)"\pQuit/Q");
        InsertMenu(file_m, 0);
    }
    DrawMenuBar();
}

int main(void)
{
    Rect win_bounds = {64, 64, 64 + kWinH, 64 + kWinW};
    EventRecord ev;

    InitGraf(&qd.thePort);
    InitFonts();
    InitWindows();
    InitMenus();
    TEInit();
    InitDialogs(NULL);
    InitCursor();
    setup_menus();

    s_win = NewCWindow(
        NULL, &win_bounds, (ConstStr255Param)"\pBounceRust 1.1",
        true, documentProc, (WindowPtr)-1L, true, 0L);
    if (!s_win) {
        return 1;
    }
    if (!SheepHybridCanvasInit(&s_canvas, kCanvasW, kCanvasH)) {
        snprintf(s_status, sizeof(s_status), "Failed to allocate 32-bit GWorld");
        s_state = kStateError;
    }

    while (!s_done) {
        unsigned long sleep_ticks = (s_state == kStateRunning) ? 1u : 2u;
        if (WaitNextEvent(everyEvent, &ev, sleep_ticks, NULL)) {
            handle_event(&ev);
        }
        step_hybrid();
    }

    SheepHybridClose(&s_hybrid, SheepHybridMacTransport());
    SheepHybridCanvasDispose(&s_canvas);
    SheepHybridMacDispose();
    if (s_win) {
        DisposeWindow(s_win);
        s_win = NULL;
    }
    return 0;
}
