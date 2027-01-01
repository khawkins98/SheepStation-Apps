/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * Nonce-authenticated headless guest testbench for SheepStation-Apps #48.
 * Writes crash-resilient pre-commit journal entries to TestOut:rust_abi_report.txt
 * and emits [SHEEPSTATION-TESTBENCH]rc=<0|1> nonce=<nonce> via kGtHostCallOpcode.
 */
#include "guest_tools_common.h"
#include "sheep_abi_suite.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

enum {
    kTbMagicHeader = 0x54420100u, /* 'T','B',1,len */
    kTbProcInfo =
        kCStackBased
        | (kFourByteCode << 4)
        | (kFourByteCode << 6)
        | (kFourByteCode << 8)
};

_Static_assert(TARGET_CPU_PPC && sizeof(void *) == 4 && sizeof(UInt32) == 4,
               "Mixed Mode 68k stub requires PPC32 CFM");
_Static_assert(kTbProcInfo == 0x000003f1,
               "kCStackBased | 4B D0 result | 4B pstr | 4B out_regs");

static UInt16 kTestbenchStub[] = {
    0x2f02,            /* move.l d2,-(sp) */
    0x2f03,            /* move.l d3,-(sp) */
    0x2f2f, 0x000c,    /* move.l 12(sp),-(sp)  -> pstr */
    0x42a7,            /* clr.l  -(sp)         -> dummy return slot */
    0x7000,            /* moveq  #0,d0 */
    0x7200,            /* moveq  #0,d1 */
    0x7400,            /* moveq  #0,d2 */
    0x7600,            /* moveq  #0,d3 */
    kGtHostCallOpcode, /* M68K_EMUL_OP_DEBUG_STR */
    0x508f,            /* addq.l #8,sp */
    0x226f, 0x0010,    /* movea.l 16(sp),a1    -> out_regs */
    0x22c0,            /* move.l d0,(a1)+ */
    0x22c1,            /* move.l d1,(a1)+ */
    0x22c2,            /* move.l d2,(a1)+ */
    0x22c3,            /* move.l d3,(a1)+ */
    0x261f,            /* move.l (sp)+,d3 */
    0x241f,            /* move.l (sp)+,d2 */
    0x4e75             /* rts */
};

static UInt32 tb_invoke_bridge(const char *msg, UInt32 out_regs[4])
{
    static Boolean cache_synced = false;
    Str255 pstr;

    out_regs[0] = out_regs[1] = out_regs[2] = out_regs[3] = 0u;
    if (!gt_host_present() || msg == NULL) {
        return 0u;
    }
    gt_cstr_to_pstr(msg, pstr);
    if (!cache_synced) {
        MakeDataExecutable(kTestbenchStub, sizeof(kTestbenchStub));
        cache_synced = true;
    }
    return (UInt32)CallUniversalProc((UniversalProcPtr)(void *)kTestbenchStub,
                                     kTbProcInfo, pstr, out_regs);
}

static Boolean tb_query_nonce(char *out, size_t cap)
{
    UInt32 regs[4];
    UInt32 len, i;

    if (out == NULL || cap == 0u || !gt_host_present()) {
        return false;
    }
    out[0] = '\0';
    tb_invoke_bridge("[SHEEPSTATION-TESTBENCH]nonce", regs);
    if ((regs[0] & 0xffffff00u) != kTbMagicHeader) {
        return false;
    }
    len = regs[0] & 0xffu;
    if (len == 0u || len > 12u || (size_t)len >= cap) {
        return false;
    }
    for (i = 0u; i < len; ++i) {
        UInt32 word = regs[1u + (i / 4u)];
        unsigned shift = 24u - 8u * (i % 4u);
        out[i] = (char)((word >> shift) & 0xffu);
    }
    out[len] = '\0';
    return true;
}

static Boolean tb_read_nonce_file(char *out, size_t cap)
{
    FSSpec spec;
    size_t len = 0u, start = 0u;

    if (out == NULL || cap == 0u) {
        return false;
    }
    out[0] = '\0';
    if (gt_document_beside_me((ConstStr255Param)"\pTestbenchNonce", &spec) != noErr) {
        return false;
    }
    if (gt_read_file_text(&spec, out, cap, &len) != noErr) {
        return false;
    }
    while (len > 0u && (out[len - 1u] == '\r' || out[len - 1u] == '\n' ||
                        out[len - 1u] == ' ' || out[len - 1u] == '\t')) {
        out[--len] = '\0';
    }
    while (start < len && (out[start] == ' ' || out[start] == '\t')) {
        ++start;
    }
    if (start > 0u) {
        memmove(out, out + start, len - start + 1u);
    }
    return out[0] != '\0';
}

static Boolean tb_report_auto(unsigned rc, char *out_nonce, size_t cap)
{
    char msg[128];
    UInt32 regs[4];

    if (out_nonce == NULL || cap == 0u || !gt_host_present() || rc > 49u) {
        return false;
    }
    if (!tb_read_nonce_file(out_nonce, cap)) {
        if (!tb_query_nonce(out_nonce, cap)) {
            return false;
        }
    }
    if (out_nonce[0] == '\0' || strlen(out_nonce) > 64u) {
        return false;
    }
    snprintf(msg, sizeof(msg), "[SHEEPSTATION-TESTBENCH]rc=%u nonce=%s", rc, out_nonce);
    tb_invoke_bridge(msg, regs);
    return regs[0] == 1u;
}

typedef struct ProbeJournal {
    short refnum;
    short vrefnum;
    Boolean open;
} ProbeJournal;

static Boolean find_named_volume(const char *target_name, short *out_vref)
{
    HParamBlockRec pb;
    Str63 vname;
    size_t tlen = strlen(target_name);

    for (short idx = 1; idx <= 32; ++idx) {
        memset(&pb, 0, sizeof(pb));
        memset(vname, 0, sizeof(vname));
        pb.volumeParam.ioNamePtr = vname;
        pb.volumeParam.ioVolIndex = idx;
        if (PBHGetVInfoSync(&pb) != noErr) {
            break;
        }
        if (gt_is_ejected(&pb)) continue;
        if ((size_t)vname[0] == tlen && memcmp(vname + 1, target_name, tlen) == 0) {
            *out_vref = pb.volumeParam.ioVRefNum;
            return true;
        }
    }
    return false;
}

static Boolean journal_open(ProbeJournal *log, const char *filename)
{
    FSSpec spec;
    Str255 pname;
    short vref = 0;
    OSErr err;

    memset(log, 0, sizeof(*log));
    gt_cstr_to_pstr(filename, pname);
    if (find_named_volume("TestOut", &vref)) {
        err = FSMakeFSSpec(vref, 2L, pname, &spec);
    } else {
        err = gt_document_beside_me(pname, &spec);
    }
    if (err != noErr && err != fnfErr) {
        return false;
    }
    err = FSpCreate(&spec, 'RaP1', 'TEXT', smSystemScript);
    if (err != noErr && err != dupFNErr) {
        return false;
    }
    err = FSpOpenDF(&spec, fsRdWrPerm, &log->refnum);
    if (err != noErr) {
        return false;
    }
    (void)SetEOF(log->refnum, 0);
    log->vrefnum = spec.vRefNum;
    log->open = true;
    return true;
}

static void journal_flush(ProbeJournal *log)
{
    if (log->open) {
        (void)FlushVol(NULL, log->vrefnum);
    }
}

static void journal_line(ProbeJournal *log, const char *fmt, ...)
{
    char buf[512];
    va_list ap;
    int n;
    LONGINT cnt;

    if (!log->open) {
        return;
    }
    va_start(ap, fmt);
    n = vsnprintf(buf, sizeof(buf) - 2u, fmt, ap);
    va_end(ap);
    if (n < 0) {
        return;
    }
    if ((size_t)n > sizeof(buf) - 2u) {
        n = (int)(sizeof(buf) - 2u);
    }
    buf[n++] = '\n';
    buf[n] = '\0';
    cnt = (LONGINT)n;
    (void)FSWrite(log->refnum, &cnt, buf);
    journal_flush(log);
}

static Boolean journal_begin_entry(ProbeJournal *log, const char *tag, long *out_pos)
{
    char buf[256];
    long pos = 0;
    int n;
    LONGINT cnt;

    if (!log->open || tag == NULL || out_pos == NULL) {
        return false;
    }
    if (GetFPos(log->refnum, &pos) != noErr) {
        return false;
    }
    n = snprintf(buf, sizeof(buf) - 2u, "FAIL %s interrupted", tag);
    if (n < 0) {
        return false;
    }
    if ((size_t)n > sizeof(buf) - 2u) {
        n = (int)(sizeof(buf) - 2u);
    }
    buf[n++] = '\n';
    buf[n] = '\0';
    cnt = (LONGINT)n;
    if (FSWrite(log->refnum, &cnt, buf) != noErr) {
        return false;
    }
    journal_flush(log);
    *out_pos = pos;
    return true;
}

static Boolean journal_commit_entry(ProbeJournal *log, long pos, const char *status,
                                    const char *tag, const char *detail)
{
    char buf[512];
    int n;
    LONGINT cnt;

    if (!log->open || pos < 0 || SetFPos(log->refnum, fsFromStart, pos) != noErr) {
        return false;
    }
    n = snprintf(buf, sizeof(buf) - 2u, "%s %s %s", status, tag, detail ? detail : "");
    if (n < 0) {
        return false;
    }
    if ((size_t)n > sizeof(buf) - 2u) {
        n = (int)(sizeof(buf) - 2u);
    }
    buf[n++] = '\n';
    buf[n] = '\0';
    cnt = (LONGINT)n;
    if (FSWrite(log->refnum, &cnt, buf) != noErr) {
        return false;
    }
    (void)SetEOF(log->refnum, pos + (long)cnt);
    journal_flush(log);
    return true;
}

static void journal_close(ProbeJournal *log)
{
    if (log->open) {
        journal_flush(log);
        (void)FSClose(log->refnum);
        log->open = false;
    }
}

int main(void)
{
    static const char *const kTags[10] = {
        "SCALAR",
        "INTERLEAVED_FP",
        "POINT_SHIM",
        "LARGE_OUTPTR",
        "CALLBACK_C_TO_RUST",
        "CALLBACK_RUST_TO_C",
        "SRET_ISOLATED",
        "LAYOUT_GUARD",
        "LAYOUT_MISMATCH_NEG",
        "OOM_LIVE_BUF"
    };
    ProbeJournal log;
    SheepAbiProbeEntry entry;
    unsigned pass_count = 0u;
    unsigned fail_count = 0u;
    char nonce[65];

    gt_init_toolbox();
    if (!journal_open(&log, "rust_abi_report.txt")) {
        (void)tb_report_auto(1u, nonce, sizeof(nonce));
        return 1;
    }

    journal_line(&log, "SHEEPKIT_RUST_ABI_REPORT v1");
    for (unsigned i = 0u; i < 10u; ++i) {
        long pos = 0;
        (void)journal_begin_entry(&log, kTags[i], &pos);
        abi_run_single_probe(i, 1u, &entry);
        if (entry.passed) {
            ++pass_count;
            (void)journal_commit_entry(&log, pos, "PASS", entry.tag, entry.detail);
        } else {
            ++fail_count;
            (void)journal_commit_entry(&log, pos, "FAIL", entry.tag, entry.detail);
        }
    }

    journal_line(&log, "SUMMARY pass=%u fail=%u alloc_calls=%lu live_allocs=%lu",
                 pass_count, fail_count, sheep_rt_alloc_calls(), sheep_rt_live_allocs());
    journal_close(&log);

    unsigned rc = (fail_count == 0u && pass_count == 10u) ? 0u : 1u;
    nonce[0] = '\0';
    (void)tb_report_auto(rc, nonce, sizeof(nonce));
    return (int)rc;
}
