#include "LabKit.h"
#include "Platinum.h"
#include "tonecheck_core.h"

#include <stdio.h>
#include <string.h>

enum {
    CmdTone  = 1,
    CmdRerun = 2,
    CmdQuit  = 3
};

enum {
    WinW = 520,
    WinH = 336,
    TileX = 16,
    TileY = 20,
    PanelX = 290,
    PanelW = 214,
    ValX = 368,
    DocHandle = 1,
    WaitReplyTicks = SH_DEFAULT_REPLY_TIMEOUT_TICKS,
    WaitTileTicks = SH_DEFAULT_REPLY_TIMEOUT_TICKS
};

static const LabItem kMenu[] = {
    {"Cycle Tone", 'T', CmdTone},
    {"Re-run", 'R', CmdRerun},
    {"Quit", 'Q', CmdQuit},
    {0, 0, 0}
};

/* Static buffers keep heap traffic zero per rendered frame. */
static SheepHybridSession s_hybrid;
static uint8_t s_req_buf[16];
static uint8_t s_tile_buf[TC_TILE_BYTES];
static short s_fork_ref = 0;

static GWorldPtr s_gworld;
static const Rect s_tile_src = {0, 0, TC_TILE_HEIGHT, TC_TILE_WIDTH};
static const Rect s_tile_dst = {TileY, TileX, TileY + TC_TILE_HEIGHT, TileX + TC_TILE_WIDTH};

/*
 * 68k MixedMode stub matching kit/SheepKit/StationNative.h
 * (kCStackBased, void(const uint8_t *pstr, uint32_t *regs)):
 *   4(sp) == pstr at 0xfe67, d0..d3 zeroed before trap, saved back to regs[0..3].
 */
static uint16_t kHybridTrapStub[] = {
    0x2f02,
    0x2f03,
    0x2f2f, 0x000c,
    0x42a7,
    0x7000,
    0x7200,
    0x7400,
    0x7600,
    0xfe67,
    0x508f,
    0x226f, 0x0010,
    0x22c0,
    0x22c1,
    0x22c2,
    0x22c3,
    0x261f,
    0x241f,
    0x4e75
};

/* kCStackBased(1) | noResult(0) | arg1=FourByte(3<<6) | arg2=FourByte(3<<8) */
enum {
    kHybridTrapProcInfo = 0x000003C1u
};

static int mac_gestalt(void *user, uint32_t selector, uint32_t *out_val)
{
    LONGINT val = 0;
    OSErr err;
    (void)user;
    err = Gestalt((OSType)selector, &val);
    if (out_val) {
        *out_val = (uint32_t)val;
    }
    return (int)err;
}

static int mac_trap(void *user, const uint8_t *pstr, uint32_t out_regs[4])
{
    static int s_stub_synced = 0;
    UniversalProcPtr upp;
    (void)user;

    out_regs[0] = out_regs[1] = out_regs[2] = out_regs[3] = 0u;
    if (!s_stub_synced) {
        MakeDataExecutable(kHybridTrapStub, sizeof(kHybridTrapStub));
        s_stub_synced = 1;
    }
    upp = NewRoutineDescriptor((ProcPtr)kHybridTrapStub, kHybridTrapProcInfo, kM68kISA);
    if (!upp) {
        return 0;
    }
    CallUniversalProc(upp, kHybridTrapProcInfo, pstr, out_regs);
    DisposeRoutineDescriptor(upp);
    return 1;
}

static int mac_read_manifest(void *user, uint8_t out_buf[SH_MANIFEST_LEN])
{
    Handle mh;
    (void)user;
    mh = Get1Resource(SH_MANIFEST_RES_TYPE, SH_MANIFEST_RES_ID);
    if (!mh || ResError() != noErr || GetHandleSize(mh) != (Size)SH_MANIFEST_LEN) {
        if (mh) ReleaseResource(mh);
        return -1;
    }
    memcpy(out_buf, *mh, SH_MANIFEST_LEN);
    ReleaseResource(mh);
    return 0;
}

static int mac_open_fork(void *user, uint32_t *out_eof)
{
    ProcessSerialNumber psn;
    ProcessInfoRec pinfo;
    FSSpec app_spec;
    LONGINT eof_len = 0;
    (void)user;

    psn.highLongOfPSN = 0;
    psn.lowLongOfPSN = kCurrentProcess;
    memset(&pinfo, 0, sizeof(pinfo));
    memset(&app_spec, 0, sizeof(app_spec));
    pinfo.processInfoLength = sizeof(pinfo);
    pinfo.processAppSpec = &app_spec;
    if (GetProcessInformation(&psn, &pinfo) != noErr) {
        return -1;
    }
    if (FSpOpenDF(&app_spec, fsRdPerm, &s_fork_ref) != noErr) {
        s_fork_ref = 0;
        return -1;
    }
    if (GetEOF(s_fork_ref, &eof_len) != noErr || eof_len < 0) {
        FSClose(s_fork_ref);
        s_fork_ref = 0;
        return -1;
    }
    if (out_eof) {
        *out_eof = (uint32_t)eof_len;
    }
    return 0;
}

static int mac_seek_fork(void *user, uint32_t offset)
{
    (void)user;
    if (s_fork_ref == 0) return -1;
    return (SetFPos(s_fork_ref, fsFromStart, (long)offset) == noErr) ? 0 : -1;
}

static int mac_read_fork(void *user, uint8_t *dst, uint32_t want, uint32_t *out_got)
{
    LONGINT count = (LONGINT)want;
    OSErr err;
    (void)user;
    if (s_fork_ref == 0) return -1;
    err = FSRead(s_fork_ref, &count, dst);
    if (err != noErr && !(err == eofErr && count == (LONGINT)want)) {
        return -1;
    }
    if (out_got) {
        *out_got = (uint32_t)count;
    }
    return 0;
}

static void mac_close_fork(void *user)
{
    (void)user;
    if (s_fork_ref != 0) {
        FSClose(s_fork_ref);
        s_fork_ref = 0;
    }
}

static uint32_t mac_ticks(void *user)
{
    (void)user;
    return (uint32_t)TickCount();
}

static const SheepHybridTransport kMacTransport = {
    NULL,
    mac_gestalt,
    mac_trap,
    mac_read_manifest,
    mac_open_fork,
    mac_seek_fork,
    mac_read_fork,
    mac_close_fork,
    mac_ticks
};

typedef struct {
    tc_state state;
    uint32_t active_req_id;
    uint32_t active_tile_req_id;
    uint8_t tone_level;
    uint8_t variant;
    uint32_t doc_rev;
    uint32_t expected_tile_fnv;
    uint32_t got_tile_fnv;
    uint32_t last_tile_seq;
    int tile_ready;
    int tile_sha_ok;
    int gworld_ok;
    int tile_terminal;
    ULONGINT start_ticks;
    ULONGINT wait_start_ticks;
    uint32_t elapsed_ticks;
    int overall_ok;
    char session_str[32];
    char variant_str[24];
    char rev_tone_str[28];
    char sha_str[32];
    char overall_str[28];
    char detail_str[72];
} ToneCtx;

static ToneCtx s_ctx;

static void finish_with(const char *overall, const char *detail, int ok, int close_session)
{
    char detail_copy[sizeof(s_ctx.detail_str)];
    snprintf(detail_copy, sizeof(detail_copy), "%s", detail ? detail : "");
    if (close_session) {
        SheepHybridClose(&s_hybrid, &kMacTransport);
    }
    s_ctx.elapsed_ticks = (uint32_t)(TickCount() - s_ctx.start_ticks);
    snprintf(s_ctx.overall_str, sizeof(s_ctx.overall_str), "%s", overall);
    snprintf(s_ctx.detail_str, sizeof(s_ctx.detail_str), "%s", detail_copy);
    s_ctx.overall_ok = ok;
    s_ctx.state = TC_ST_DONE;
    LabRefresh();
}

static void reset_run(uint8_t tone_level)
{
    SheepHybridClose(&s_hybrid, &kMacTransport);
    memset(&s_ctx, 0, sizeof(s_ctx));
    s_ctx.tone_level = (tone_level <= TC_MAX_TONE) ? tone_level : TC_DEFAULT_TONE;
    snprintf(s_ctx.session_str, sizeof(s_ctx.session_str), "N/A");
    snprintf(s_ctx.variant_str, sizeof(s_ctx.variant_str), "PENDING");
    snprintf(s_ctx.rev_tone_str, sizeof(s_ctx.rev_tone_str), "r0 / t%u", (unsigned)s_ctx.tone_level);
    snprintf(s_ctx.sha_str, sizeof(s_ctx.sha_str), "PENDING");
    snprintf(s_ctx.overall_str, sizeof(s_ctx.overall_str), "RUNNING");
    snprintf(s_ctx.detail_str, sizeof(s_ctx.detail_str), "Starting discovery...");
    s_ctx.start_ticks = TickCount();

    if (!SheepHybridDiscover(&s_hybrid, &kMacTransport, SH_CAP_VIEWPORT_TILES)) {
        finish_with(s_hybrid.status_str, s_hybrid.detail_str, 0, 0);
        return;
    }
    if (!SheepHybridOpen(&s_hybrid, &kMacTransport, SH_FEAT_VIEWPORT_TILES)) {
        finish_with(s_hybrid.status_str, s_hybrid.detail_str, 0, 0);
        return;
    }
    s_ctx.state = TC_ST_OPENING;
    snprintf(s_ctx.detail_str, sizeof(s_ctx.detail_str), "%s", s_hybrid.detail_str);
    LabRefresh();
}

static void step_opening(void)
{
    SheepHybridState prev = s_hybrid.state;
    (void)SheepHybridStep(&s_hybrid, &kMacTransport);
    if (s_hybrid.state == SH_STATE_READY) {
        s_ctx.state = TC_ST_VIEWPORT_OPEN;
        snprintf(s_ctx.detail_str, sizeof(s_ctx.detail_str), "Opening viewport...");
        LabRefresh();
    } else if (s_hybrid.state == SH_STATE_FAILED) {
        finish_with(s_hybrid.status_str, s_hybrid.detail_str, 0, 0);
    } else if (s_hybrid.state != prev) {
        snprintf(s_ctx.detail_str, sizeof(s_ctx.detail_str), "%s", s_hybrid.detail_str);
        LabRefresh();
    }
}

static void step_viewport_open(void)
{
    uint32_t vp_gen = 0u;
    if (!SheepHybridOpenViewport(
            &s_hybrid, &kMacTransport,
            TC_TILE_WIDTH, TC_TILE_HEIGHT, TC_TILE_WIDTH, TC_MAX_INFLIGHT_TILES,
            &vp_gen)) {
        finish_with(s_hybrid.status_str, "VIEWPORT_OPEN rejected", 0, 1);
        return;
    }
    snprintf(s_ctx.session_str, sizeof(s_ctx.session_str), "%lu/%lu (vp %lu)",
             (unsigned long)s_hybrid.session_id,
             (unsigned long)s_hybrid.session_gen,
             (unsigned long)vp_gen);
    s_ctx.state = TC_ST_SUBMIT;
    snprintf(s_ctx.detail_str, sizeof(s_ctx.detail_str), "Submitting tone %u...", (unsigned)s_ctx.tone_level);
    LabRefresh();
}

static void step_submit(void)
{
    uint32_t req_id = 0u;
    s_req_buf[0] = s_ctx.tone_level;
    if (!SheepHybridSubmit(
            &s_hybrid, &kMacTransport,
            DocHandle, s_ctx.doc_rev, TC_APP_OP_SET_TONE,
            (uint32_t)(uintptr_t)s_req_buf, 1u, &req_id)) {
        finish_with(s_hybrid.status_str, "SUBMIT rejected", 0, 1);
        return;
    }
    s_ctx.active_req_id = req_id;
    s_ctx.wait_start_ticks = TickCount();
    s_ctx.state = TC_ST_WAIT_REPLY;
    LabRefresh();
}

static void step_wait_reply(void)
{
    SheepHybridReply rep;
    if (!SheepHybridPoll(
            &s_hybrid, &kMacTransport,
            (uint32_t)(uintptr_t)s_hybrid.chunk_buf, SH_MAX_CHUNK, &rep)) {
        finish_with("INTERNAL", "Trap failed in POLL", 0, 1);
        return;
    }
    if (rep.is_error) {
        if (rep.code == SH_ERR_NO_DATA) {
            if ((uint32_t)(TickCount() - s_ctx.wait_start_ticks) >= WaitReplyTicks) {
                finish_with("TIMEOUT", "Timed out waiting for JOB_REPLY", 0, 1);
            }
            return;
        }
        finish_with(SheepHybridErrorName(rep.code), "POLL error waiting for reply", 0, 1);
        return;
    }
    if (rep.ok && rep.code == SH_EVT_JOB_REPLY) {
        tc_dispatch_reply drep;
        if (rep.d1 != s_ctx.active_req_id) {
            finish_with("FAIL", "Reply request_id mismatch", 0, 1);
            return;
        }
        if (!tc_decode_dispatch_reply(s_hybrid.chunk_buf, (size_t)rep.d3, &drep)) {
            finish_with("FAIL", "Invalid 8-byte dispatch reply", 0, 1);
            return;
        }
        s_ctx.variant = drep.variant;
        s_ctx.tone_level = drep.tone_level;
        s_ctx.doc_rev = (rep.d2 != 0u) ? rep.d2 : (s_ctx.doc_rev + 1u);
        s_ctx.expected_tile_fnv = drep.tile_fnv1a32;
        snprintf(s_ctx.variant_str, sizeof(s_ctx.variant_str), "%s", tc_variant_label(s_ctx.variant));
        snprintf(s_ctx.rev_tone_str, sizeof(s_ctx.rev_tone_str), "r%lu / tone %u",
                 (unsigned long)s_ctx.doc_rev, (unsigned)s_ctx.tone_level);
        s_ctx.state = TC_ST_RENDER_TILE;
        snprintf(s_ctx.detail_str, sizeof(s_ctx.detail_str), "Requesting 256x256 tile...");
        LabRefresh();
        return;
    }
    if (rep.ok && rep.code == SH_EVT_JOB_ERROR) {
        finish_with(SheepHybridErrorName((uint16_t)rep.d2), "Worker returned job error", 0, 1);
        return;
    }
    if (rep.ok && rep.code == SH_EVT_SESSION_CLOSED) {
        finish_with("EXITED", "Session closed by host", 0, 1);
    }
}

static void step_render_tile(void)
{
    uint32_t req_id = 0u;
    if (!SheepHybridRequestTile(
            &s_hybrid, &kMacTransport,
            DocHandle, 0, 0, TC_TILE_WIDTH, TC_TILE_HEIGHT, &req_id)) {
        finish_with(s_hybrid.status_str, "RENDER_TILE rejected", 0, 1);
        return;
    }
    s_ctx.active_tile_req_id = req_id;
    s_ctx.tile_terminal = 0;
    s_ctx.wait_start_ticks = TickCount();
    s_ctx.state = TC_ST_WAIT_TILE;
}

static int blit_tile_to_gworld(const uint8_t *rgba)
{
    PixMapHandle pixels;
    uint8_t *base;
    size_t stride;

    if (!s_gworld) {
        return 0;
    }
    pixels = GetGWorldPixMap(s_gworld);
    if (!pixels || !LockPixels(pixels)) {
        return 0;
    }
    base = (uint8_t *)GetPixBaseAddr(pixels);
    stride = (size_t)((*pixels)->rowBytes & 0x3FFFu);
    if (!base || stride < TC_TILE_WIDTH * 4u) {
        UnlockPixels(pixels);
        return 0;
    }
    tc_rgba8_to_qd_argb(rgba, base, TC_TILE_WIDTH, TC_TILE_HEIGHT, stride);
    UnlockPixels(pixels);
    return 1;
}

static int on_tile_frame(
    void *user,
    uint32_t viewport_gen,
    uint32_t tile_seq,
    const uint8_t *pixels,
    uint32_t byte_len)
{
    (void)user;
    (void)SheepHybridAckTile(&s_hybrid, &kMacTransport, viewport_gen, tile_seq, NULL);
    s_ctx.tile_terminal = 1;

    if (byte_len != TC_TILE_BYTES) {
        snprintf(s_ctx.sha_str, sizeof(s_ctx.sha_str), "BAD LEN %lu", (unsigned long)byte_len);
        finish_with("FAIL", "Unexpected tile byte length", 0, 1);
        return 0;
    }
    s_ctx.last_tile_seq = tile_seq;
    s_ctx.got_tile_fnv = SheepHybridFnv1a32(pixels, TC_TILE_BYTES);
    s_ctx.tile_sha_ok = (s_ctx.got_tile_fnv == s_ctx.expected_tile_fnv);
    s_ctx.gworld_ok = blit_tile_to_gworld(pixels);
    s_ctx.tile_ready = 1;

    if (s_ctx.tile_sha_ok && s_ctx.gworld_ok) {
        snprintf(s_ctx.sha_str, sizeof(s_ctx.sha_str), "%08lx OK",
                 (unsigned long)s_ctx.got_tile_fnv);
        finish_with("PASS", s_hybrid.manifest.app_version, 1, 0);
    } else if (!s_ctx.tile_sha_ok) {
        snprintf(s_ctx.sha_str, sizeof(s_ctx.sha_str), "%08lx BAD",
                 (unsigned long)s_ctx.got_tile_fnv);
        finish_with("FAIL", "Tile FNV-1a mismatch", 0, 0);
    } else {
        snprintf(s_ctx.sha_str, sizeof(s_ctx.sha_str), "%08lx OK",
                 (unsigned long)s_ctx.got_tile_fnv);
        finish_with("FAIL", "GWorld blit failed", 0, 0);
    }
    return 0;
}

static void step_wait_tile(void)
{
    SheepHybridPollBudget budget;
    SheepHybridReply last_rep;
    int rc;

    memset(&last_rep, 0, sizeof(last_rep));
    SheepHybridPollBudgetInit(&budget, (uint32_t)TickCount(), TC_IDLE_POLL_BUDGET, SH_IDLE_MAX_TICKS);
    rc = SheepHybridDrainTiles(
        &s_hybrid, &kMacTransport, s_tile_buf, TC_TILE_BYTES, &budget, on_tile_frame, NULL, &last_rep);
    if (s_ctx.tile_terminal) {
        return;
    }
    if (rc < 0) {
        if (last_rep.is_error) {
            finish_with(SheepHybridErrorName(last_rep.code), "POLL error waiting for tile", 0, 1);
        } else if (last_rep.ok && last_rep.code == SH_EVT_JOB_ERROR) {
            finish_with(SheepHybridErrorName((uint16_t)last_rep.d2), "Worker error rendering tile", 0, 1);
        } else if (last_rep.ok && last_rep.code == SH_EVT_SESSION_CLOSED) {
            finish_with("EXITED", "Session closed by host", 0, 1);
        } else {
            finish_with("INTERNAL", "Trap failed in POLL", 0, 1);
        }
        return;
    }
    if (last_rep.is_error && last_rep.code == SH_ERR_NO_DATA) {
        if ((uint32_t)(TickCount() - s_ctx.wait_start_ticks) >= WaitTileTicks) {
            finish_with("TIMEOUT", "Timed out waiting for TILE_FRAME", 0, 1);
        }
    }
}

static void draw_row(int y, const char *key, const char *val, unsigned long val_color)
{
    font(10, bold, LabText());
    label(PanelX, y, key);
    font(10, normal, val_color);
    clipped(ValX, y, (PanelX + PanelW) - ValX, (char *)val);
}

static void draw_tile_area(void)
{
    bevel(TileX - 1, TileY - 1, TC_TILE_WIDTH + 2, TC_TILE_HEIGHT + 2, shade, 1);

    if (s_ctx.tile_ready && s_gworld && s_ctx.gworld_ok) {
        PixMapHandle pixels = GetGWorldPixMap(s_gworld);
        if (pixels && LockPixels(pixels)) {
            CGrafPtr saved;
            GDHandle device;
            RGBColor fg, bg;
            GetGWorld(&saved, &device);
            GetForeColor(&fg);
            GetBackColor(&bg);
            ForeColor(blackColor);
            BackColor(whiteColor);
            CopyBits(&((GrafPtr)s_gworld)->portBits,
                     &((GrafPtr)saved)->portBits,
                     &s_tile_src, &s_tile_dst, srcCopy, NULL);
            RGBForeColor(&fg);
            RGBBackColor(&bg);
            UnlockPixels(pixels);
            return;
        }
    }

    boxFill(TileX, TileY, TC_TILE_WIDTH, TC_TILE_HEIGHT, 0xe8eaef);
    if (s_hybrid.disc.status == SH_DISCOVERY_ABSENT) {
        font(12, bold, LabText());
        label(TileX + 26, TileY + 114, "Hybrid runtime not found");
        font(10, normal, muted);
        label(TileX + 26, TileY + 134, "Running in safe classic mode.");
        label(TileX + 26, TileY + 150, "No 0xfe67 broker call was made.");
    } else if (s_hybrid.disc.status == SH_DISCOVERY_BAD_MAGIC ||
               s_hybrid.disc.status == SH_DISCOVERY_BAD_KEY) {
        font(12, bold, 0xaa2222);
        label(TileX + 28, TileY + 120, "Discovery check failed");
        font(10, normal, muted);
        label(TileX + 28, TileY + 140, "No 0xfe67 broker call was made.");
    } else {
        font(11, normal, muted);
        label(TileX + 64, TileY + 132, s_ctx.overall_ok ? "Tile ready" : "Waiting for tile...");
    }
}

static void draw_app(void)
{
    char buf[64];
    const char *disc_str = "SCANNING";
    unsigned long disc_col = muted;
    unsigned long ok_col = grape;
    unsigned long bad_col = 0xaa2222;
    unsigned long fg = LabText();

    boxFill(0, 0, WinW, WinH, LabSurface());
    draw_tile_area();

    font(14, bold, fg);
    label(PanelX, 32, "ToneCheck 1.0");
    font(9, normal, muted);
    label(PanelX, 46, "Stage 2 Viewport Tile Proof");
    boxFill(PanelX, 54, PanelW, 1, shade);

    if (s_hybrid.disc.status == SH_DISCOVERY_OK && s_hybrid.hello.ok) {
        snprintf(buf, sizeof(buf), "OK v%u.%u", s_hybrid.hello.major, s_hybrid.hello.minor);
        disc_str = buf;
        disc_col = ok_col;
    } else if (s_hybrid.disc.status == SH_DISCOVERY_ABSENT) {
        disc_str = "ABSENT";
        disc_col = muted;
    } else if (s_hybrid.disc.status == SH_DISCOVERY_BAD_MAGIC) {
        disc_str = "BAD MAGIC";
        disc_col = bad_col;
    } else if (s_hybrid.disc.status == SH_DISCOVERY_BAD_KEY) {
        disc_str = "BAD KEY";
        disc_col = bad_col;
    } else if (s_hybrid.hello_attempted && !s_hybrid.hello.ok) {
        disc_str = s_hybrid.hello.is_error
            ? SheepHybridErrorName(s_hybrid.hello.caps_or_err)
            : "HELLO FAIL";
        disc_col = bad_col;
    }

    draw_row(78,  "DISCOVERY:", disc_str, disc_col);
    draw_row(102, "SESSION:",   s_ctx.session_str, s_hybrid.open_ok ? fg : muted);
    draw_row(126, "VARIANT:",   s_ctx.variant_str,
             (s_ctx.variant == 1u) ? 0x995500 : (s_ctx.variant == 2u ? 0x0055aa : muted));
    draw_row(150, "REV / TONE:", s_ctx.rev_tone_str, fg);
    draw_row(174, "TILE SHA:",  s_ctx.sha_str,
             s_ctx.tile_sha_ok ? ok_col : (s_ctx.tile_ready ? bad_col : muted));
    snprintf(buf, sizeof(buf), "%lu ticks", (unsigned long)s_ctx.elapsed_ticks);
    draw_row(198, "ELAPSED:",   buf, fg);

    boxFill(PanelX, 218, PanelW, 1, shade);
    draw_row(242, "OVERALL:", s_ctx.overall_str, s_ctx.overall_ok ? ok_col : bad_col);
    font(9, normal, muted);
    clipped(PanelX, 260, PanelW, s_ctx.detail_str);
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
    if (id == CmdTone) {
        uint8_t next = tc_next_tone_level(s_ctx.tone_level);
        if (s_hybrid.open_ok && s_hybrid.viewport_gen != 0u && s_ctx.state == TC_ST_DONE) {
            s_ctx.tone_level = next;
            s_ctx.tile_ready = 0;
            s_ctx.tile_sha_ok = 0;
            s_ctx.gworld_ok = 0;
            s_ctx.overall_ok = 0;
            s_ctx.tile_terminal = 0;
            s_ctx.start_ticks = TickCount();
            snprintf(s_ctx.sha_str, sizeof(s_ctx.sha_str), "PENDING");
            snprintf(s_ctx.overall_str, sizeof(s_ctx.overall_str), "RUNNING");
            snprintf(s_ctx.detail_str, sizeof(s_ctx.detail_str), "Updating tone to %u...", (unsigned)next);
            s_ctx.state = TC_ST_SUBMIT;
            LabRefresh();
        } else {
            reset_run(next);
        }
    } else if (id == CmdRerun) {
        reset_run(s_ctx.tone_level);
    } else if (id == CmdQuit) {
        SheepHybridClose(&s_hybrid, &kMacTransport);
        post_quit_apple_event();
    }
}

static unsigned handle_idle(void)
{
    switch (s_ctx.state) {
        case TC_ST_IDLE:
            reset_run(TC_DEFAULT_TONE);
            return 1u;
        case TC_ST_OPENING:
            step_opening();
            return SheepHybridIdleDelayTicks(&s_hybrid, 0);
        case TC_ST_VIEWPORT_OPEN:
            step_viewport_open();
            return 1u;
        case TC_ST_SUBMIT:
            step_submit();
            return 1u;
        case TC_ST_WAIT_REPLY:
            step_wait_reply();
            return SheepHybridIdleDelayTicks(&s_hybrid, 1);
        case TC_ST_RENDER_TILE:
            step_render_tile();
            return 1u;
        case TC_ST_WAIT_TILE:
            step_wait_tile();
            return 1u;
        case TC_ST_DONE:
        default:
            return SheepHybridIdleDelayTicks(&s_hybrid, 0);
    }
}

int main(void)
{
    if (!LabBegin("ToneCheck 1.0", WinW, WinH, kMenu)) {
        return 1;
    }
    if (!LabButton(CmdTone, "Tone +", TileX, 296, 88) ||
        !LabButton(CmdRerun, "Re-run", TileX + 100, 296, 88) ||
        !LabButton(CmdQuit, "Quit", WinW - 100, 296, 84)) {
        return 1;
    }
    if (NewGWorld(&s_gworld, 32, &s_tile_src, NULL, NULL, 0) != noErr) {
        s_gworld = NULL;
    }
    s_ctx.state = TC_ST_IDLE;
    LabRun((LabActions){
        .paint = draw_app,
        .command = handle_command,
        .idle = handle_idle
    });
    SheepHybridClose(&s_hybrid, &kMacTransport);
    if (s_gworld) {
        DisposeGWorld(s_gworld);
        s_gworld = NULL;
    }
    return 0;
}
