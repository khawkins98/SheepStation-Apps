#include "SheepHybridMac.h"

#include <Multiverse.h>
#include <string.h>

/*
 * 68k MixedMode stub for OP_DEBUG_STR (0xfe67):
 *   kCStackBased, void(const uint8_t *pstr, uint32_t *regs)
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

static int s_stub_synced = 0;
static UniversalProcPtr s_trap_upp = NULL;
static short s_fork_ref = 0;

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
    (void)user;
    if (!pstr || !out_regs) {
        return 0;
    }
    out_regs[0] = out_regs[1] = out_regs[2] = out_regs[3] = 0u;
    if (!s_stub_synced) {
        MakeDataExecutable(kHybridTrapStub, sizeof(kHybridTrapStub));
        s_stub_synced = 1;
    }
    if (!s_trap_upp) {
        s_trap_upp = NewRoutineDescriptor(
            (ProcPtr)kHybridTrapStub, kHybridTrapProcInfo, kM68kISA);
        if (!s_trap_upp) {
            return 0;
        }
    }
    CallUniversalProc(s_trap_upp, kHybridTrapProcInfo, pstr, out_regs);
    return 1;
}

int SheepHybridMacReadManifest(uint8_t out_buf[SH_MANIFEST_LEN])
{
    Handle mh;
    if (!out_buf) {
        return -1;
    }
    mh = Get1Resource(SH_MANIFEST_RES_TYPE, SH_MANIFEST_RES_ID);
    if (!mh || ResError() != noErr || GetHandleSize(mh) != (Size)SH_MANIFEST_LEN) {
        if (mh) {
            ReleaseResource(mh);
        }
        return -1;
    }
    memcpy(out_buf, *mh, SH_MANIFEST_LEN);
    ReleaseResource(mh);
    return 0;
}

static int mac_read_manifest(void *user, uint8_t out_buf[SH_MANIFEST_LEN])
{
    (void)user;
    return SheepHybridMacReadManifest(out_buf);
}

static int mac_open_fork(void *user, uint32_t *out_eof)
{
    ProcessSerialNumber psn;
    ProcessInfoRec pinfo;
    FSSpec app_spec;
    LONGINT eof_len = 0;
    (void)user;

    SheepHybridMacClose();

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
        SheepHybridMacClose();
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
    if (s_fork_ref == 0 || offset > 0x7FFFFFFFu) {
        return -1;
    }
    return (SetFPos(s_fork_ref, fsFromStart, (long)offset) == noErr) ? 0 : -1;
}

static int mac_read_fork(void *user, uint8_t *dst, uint32_t want, uint32_t *out_got)
{
    LONGINT count;
    OSErr err;
    (void)user;
    if (s_fork_ref == 0 || !dst || want > 0x7FFFFFFFu) {
        return -1;
    }
    count = (LONGINT)want;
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
    SheepHybridMacClose();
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

const SheepHybridTransport *SheepHybridMacTransport(void)
{
    return &kMacTransport;
}

void SheepHybridMacClose(void)
{
    if (s_fork_ref != 0) {
        FSClose(s_fork_ref);
        s_fork_ref = 0;
    }
}

void SheepHybridMacDispose(void)
{
    SheepHybridMacClose();
    if (s_trap_upp) {
        DisposeRoutineDescriptor(s_trap_upp);
        s_trap_upp = NULL;
    }
}
