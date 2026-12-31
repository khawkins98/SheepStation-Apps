#include "LabKit.h"
#include "Platinum.h"
#include "SheepHybridMac.h"
#include "typecheck_core.h"

#include <stdio.h>
#include <string.h>

enum {
    CmdCycle = 1,
    CmdRerun = 2,
    CmdQuit = 3
};

enum {
    WinW = 492,
    WinH = 296
};

static const LabItem kMenu[] = {
    {"Cycle Output", 'C', CmdCycle},
    {"Re-run", 'R', CmdRerun},
    {"Quit", 'Q', LabQuit},
    {0, 0, 0}
};

/* Static session struct keeps stack usage tiny and SIZE partition fixed at 16 MiB. */
static tc_session s_session;

static void draw_row(int y, const char *key, const char *val, int val_size, unsigned long val_color)
{
    font(10, bold, LabText());
    label(20, y, key);
    font(val_size, normal, val_color);
    label(112, y, val);
}

static void draw_typecheck(void)
{
    char buf[128];
    const char *disc_str = "SCANNING";
    unsigned long disc_col = muted;
    unsigned long ok_col = grape;
    unsigned long bad_col = 0xaa2222;
    unsigned long fg = LabText();
    uint32_t i;

    boxFill(0, 0, WinW, WinH, LabSurface());
    font(16, bold, fg);
    label(20, 26, "TypeCheck 1.0");
    font(10, normal, muted);
    label(156, 26, "Plain Byte-Reply Text Probe");
    boxFill(20, 36, WinW - 40, 1, shade);

    if (s_session.hybrid.disc.status == SH_DISCOVERY_OK && s_session.hybrid.hello.ok) {
        snprintf(buf, sizeof(buf), "OK v%u.%u (caps=0x%04x)",
                 s_session.hybrid.hello.major,
                 s_session.hybrid.hello.minor,
                 s_session.hybrid.hello.caps_or_err);
        disc_str = buf;
        disc_col = ok_col;
    } else if (s_session.hybrid.disc.status == SH_DISCOVERY_ABSENT) {
        disc_str = "ABSENT";
        disc_col = muted;
    } else if (s_session.hybrid.disc.status == SH_DISCOVERY_BAD_MAGIC) {
        disc_str = "BAD MAGIC";
        disc_col = bad_col;
    } else if (s_session.hybrid.disc.status == SH_DISCOVERY_BAD_KEY) {
        disc_str = "BAD KEY";
        disc_col = bad_col;
    } else if (s_session.hybrid.hello_attempted && !s_session.hybrid.hello.ok) {
        disc_str = s_session.hybrid.hello.is_error
            ? SheepHybridErrorName(s_session.hybrid.hello.caps_or_err)
            : "HELLO FAIL";
        disc_col = bad_col;
    }
    draw_row(56, "DISCOVERY:", disc_str, 10, disc_col);

    if (s_session.hybrid.boot_epoch != 0u) {
        uint32_t disp_id = s_session.hybrid.session_id != 0u
            ? s_session.hybrid.session_id : s_session.hybrid.last_session_id;
        uint32_t disp_gen = s_session.hybrid.session_gen != 0u
            ? s_session.hybrid.session_gen : s_session.hybrid.last_session_gen;
        snprintf(buf, sizeof(buf), "0x%08lX", (unsigned long)s_session.hybrid.boot_epoch);
        draw_row(76, "EPOCH:", buf, 10, fg);
        font(10, bold, fg);
        label(230, 76, "SESSION:");
        font(10, normal, fg);
        snprintf(buf, sizeof(buf), "%lu / %lu", (unsigned long)disp_id, (unsigned long)disp_gen);
        label(292, 76, buf);
    } else {
        draw_row(76, "EPOCH:", "N/A", 10, muted);
        font(10, bold, fg);
        label(230, 76, "SESSION:");
        font(10, normal, muted);
        label(292, 76, s_session.session_str);
    }

    draw_row(96, "INPUT:", TC_INPUT_TEXT, 10, fg);
    boxFill(20, 108, WinW - 40, 1, shade);

    for (i = 0; i < TC_APP_OP_COUNT; i++) {
        char key[24];
        int y = 128 + (int)i * 20;
        int sel = (i == s_session.selected_op_idx);
        snprintf(key, sizeof(key), "%c%lu %s:",
                 sel ? '>' : ' ',
                 (unsigned long)(i + 1u),
                 tc_op_label(i));
        draw_row(y, key, s_session.op_out[i], 10,
                 s_session.op_ok[i] ? ok_col : (sel ? fg : muted));
    }

    snprintf(buf, sizeof(buf), "%s -> %s",
             tc_op_label(s_session.selected_op_idx),
             s_session.op_out[s_session.selected_op_idx]);
    draw_row(192, "SELECTED:", buf, 10, fg);

    boxFill(20, 204, WinW - 40, 1, shade);
    draw_row(224, "OVERALL:", s_session.overall_str, 12,
             s_session.overall_ok ? ok_col : bad_col);
    font(10, normal, muted);
    snprintf(buf, sizeof(buf), "%s  (%lu ticks)",
             s_session.detail_str, (unsigned long)s_session.elapsed_ticks);
    label(20, 242, buf);
}

static void post_quit_apple_event(void)
{
    ProcessSerialNumber psn = {0, kCurrentProcess};
    AEAddressDesc target = {typeNull, NULL};
    AppleEvent ev = {typeNull, NULL};

    if (AECreateDesc(typeProcessSerialNumber, &psn, sizeof(psn), &target) != noErr) {
        return;
    }
    if (AECreateAppleEvent(kCoreEventClass, kAEQuitApplication, &target,
                           kAutoGenerateReturnID, kAnyTransactionID, &ev) == noErr) {
        AESend(&ev, NULL, kAENoReply, kAENormalPriority, kAEDefaultTimeout, NULL, NULL);
        AEDisposeDesc(&ev);
    }
    AEDisposeDesc(&target);
}

static void handle_command(int id)
{
    if (id == CmdCycle) {
        tc_session_cycle(&s_session);
        LabRefresh();
    } else if (id == CmdRerun) {
        tc_session_reset(&s_session, SheepHybridMacTransport());
        LabRefresh();
    } else if (id == CmdQuit) {
        tc_session_close(&s_session, SheepHybridMacTransport());
        post_quit_apple_event();
    }
}

static unsigned handle_idle(void)
{
    tc_state prev = s_session.state;
    unsigned wait = tc_session_step(&s_session, SheepHybridMacTransport());
    if (s_session.state != prev) {
        LabRefresh();
    }
    return wait;
}

int main(void)
{
    if (!LabBegin("TypeCheck 1.0", WinW, WinH, kMenu)) {
        return 1;
    }
    if (!LabButton(CmdCycle, "Cycle", 20, 256, 84) ||
        !LabButton(CmdRerun, "Re-run", 116, 256, 84) ||
        !LabButton(CmdQuit, "Quit", WinW - 104, 256, 84)) {
        return 1;
    }
    s_session.state = TC_ST_IDLE;
    LabRun((LabActions){
        .paint = draw_typecheck,
        .command = handle_command,
        .idle = handle_idle
    });
    tc_session_close(&s_session, SheepHybridMacTransport());
    SheepHybridMacDispose();
    return 0;
}
