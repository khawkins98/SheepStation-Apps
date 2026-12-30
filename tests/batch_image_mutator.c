/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * Disposable Classic Mac OS 9 guest test helper for SheepBatchImage (#49).
 * Never staged on SheepBatchImage.dsk or release suites; placed only on a
 * temporary BatchWork test disk to mutate BatchInput files during active
 * conversion:
 *   - b_02_readpub.bmp between read (startNextFile) and publish (publishCompletedFile)
 *   - c_03_scanread.bmp between scan (scanInputFolder) and read (startNextFile)
 */
#include "LabKit.h"
#include "Forks.h"

#include <stdio.h>
#include <string.h>

enum {
    kMutatorTickDelay = 1u
};

static const LabItem g_menu[] = {
    {"Quit", 'Q', LabQuit},
    {0}
};

static Folder g_work_root = {0, 0};
static Folder g_input_dir = {0, 0};
static Folder g_output_dir = {0, 0};
static int g_dirs_ok = 0;
static int g_done_mutating = 0;
static char g_status[128] = "Waiting for BatchWork:BatchOutput:a_01_warm_out.bmp";

static void make_spec(Folder parent, const char *name, FSSpec *out)
{
    size_t len = strlen(name);
    if (len > 31u) {
        len = 31u;
    }
    memset(out, 0, sizeof(*out));
    out->vRefNum = parent.vol;
    out->parID = parent.id;
    out->name[0] = (unsigned char)len;
    memcpy(out->name + 1, name, len);
}

static Boolean find_volume(const char *name, Folder *out_root)
{
    HParamBlockRec pb;
    Str63 vname;
    size_t len = strlen(name);
    for (short idx = 1; idx <= 32; ++idx) {
        memset(&pb, 0, sizeof(pb));
        memset(vname, 0, sizeof(vname));
        pb.volumeParam.ioNamePtr = vname;
        pb.volumeParam.ioVolIndex = idx;
        if (PBHGetVInfoSync(&pb) != noErr) {
            break;
        }
        if ((size_t)vname[0] == len && memcmp(vname + 1, name, len) == 0) {
            out_root->vol = pb.volumeParam.ioVRefNum;
            out_root->id = 2L;
            return true;
        }
    }
    return false;
}

static OSErr mutate_file(Folder dir, const char *name, const char *tag,
                         uint32_t *old_len, uint32_t *new_len,
                         uint32_t *old_mtime, uint32_t *new_mtime)
{
    FSSpec spec;
    CInfoPBRec pb;
    short ref = 0;
    OSErr e;
    char payload[16];

    make_spec(dir, name, &spec);
    e = fileInfo(&spec, &pb);
    if (e != noErr) {
        return e;
    }
    *old_len = (uint32_t)pb.hFileInfo.ioFlLgLen;
    *old_mtime = (uint32_t)pb.hFileInfo.ioFlMdDat;

    e = FSpOpenDF(&spec, fsRdWrPerm, &ref);
    if (e != noErr) {
        return e;
    }
    e = SetFPos(ref, fsFromLEOF, 0L);
    if (e == noErr) {
        LONGINT n = 16;
        memset(payload, 'M', sizeof(payload));
        memcpy(payload, tag, strlen(tag) < 15 ? strlen(tag) : 15);
        payload[15] = '\n';
        e = FSWrite(ref, &n, payload);
        if (e == noErr && n != 16) {
            e = ioErr;
        }
    }
    e = closeRef(&ref, e);
    if (e != noErr) {
        return e;
    }

    e = fileInfo(&spec, &pb);
    if (e == noErr) {
        pb.hFileInfo.ioDirID = spec.parID;
        pb.hFileInfo.ioFlMdDat += 5UL;
        e = PBSetCatInfoSync(&pb);
    }
    if (e == noErr) {
        e = fileInfo(&spec, &pb);
        if (e == noErr) {
            *new_len = (uint32_t)pb.hFileInfo.ioFlLgLen;
            *new_mtime = (uint32_t)pb.hFileInfo.ioFlMdDat;
        }
    }
    return e;
}

static OSErr write_receipt(const char *text)
{
    FSSpec spec;
    short ref = 0;
    OSErr e;
    LONGINT len = (LONGINT)strlen(text);

    make_spec(g_work_root, "mutator_receipt.txt", &spec);
    (void)FSpDelete(&spec);
    e = FSpCreate(&spec, 'ttxt', 'TEXT', smSystemScript);
    if (e != noErr) {
        return e;
    }
    e = FSpOpenDF(&spec, fsWrPerm, &ref);
    if (e == noErr) {
        e = writeExact(ref, (void *)text, len);
    }
    return closeRef(&ref, e);
}

static unsigned onIdle(void)
{
    FSSpec warm_out, readpub_out;
    CInfoPBRec pb;
    char receipt[512];
    uint32_t rp_ol = 0, rp_nl = 0, rp_om = 0, rp_nm = 0;
    uint32_t sr_ol = 0, sr_nl = 0, sr_om = 0, sr_nm = 0;
    int readpub_out_before = 0;
    OSErr e1, e2;

    if (!g_dirs_ok || g_done_mutating) {
        return 30u;
    }

    make_spec(g_output_dir, "a_01_warm_out.bmp", &warm_out);
    if (fileInfo(&warm_out, &pb) != noErr) {
        return kMutatorTickDelay;
    }

    make_spec(g_output_dir, "b_02_readpub_out.bmp", &readpub_out);
    readpub_out_before = (fileInfo(&readpub_out, &pb) == noErr) ? 1 : 0;

    e1 = mutate_file(g_input_dir, "b_02_readpub.bmp", "MUT_READPUB",
                     &rp_ol, &rp_nl, &rp_om, &rp_nm);
    e2 = mutate_file(g_input_dir, "c_03_scanread.bmp", "MUT_SCANRD",
                     &sr_ol, &sr_nl, &sr_om, &sr_nm);

    snprintf(
        receipt,
        sizeof(receipt),
        "armed=1\n"
        "trigger_ticks=%lu\n"
        "readpub_out_before=%d\n"
        "readpub_err=%d\n"
        "readpub_old_len=%lu\n"
        "readpub_new_len=%lu\n"
        "readpub_old_mtime=%lu\n"
        "readpub_new_mtime=%lu\n"
        "scanread_err=%d\n"
        "scanread_old_len=%lu\n"
        "scanread_new_len=%lu\n"
        "scanread_old_mtime=%lu\n"
        "scanread_new_mtime=%lu\n",
        (unsigned long)TickCount(),
        readpub_out_before,
        (int)e1,
        (unsigned long)rp_ol,
        (unsigned long)rp_nl,
        (unsigned long)rp_om,
        (unsigned long)rp_nm,
        (int)e2,
        (unsigned long)sr_ol,
        (unsigned long)sr_nl,
        (unsigned long)sr_om,
        (unsigned long)sr_nm);
    (void)write_receipt(receipt);

    g_done_mutating = 1;
    snprintf(g_status, sizeof(g_status), "Mutated (e1=%d e2=%d late=%d)",
             (int)e1, (int)e2, readpub_out_before);
    ExitToShell();
    return 30u;
}

static void drawWindow(void)
{
    Rect r;
    SetRect(&r, 0, 0, 340, 100);
    ForeColor(whiteColor);
    PaintRect(&r);
    ForeColor(blackColor);
    TextFont(3);
    TextSize(11);
    MoveTo(12, 28);
    DrawText("BatchMutator (test helper)", 0, 26);
    MoveTo(12, 54);
    DrawText(g_status, 0, (short)strlen(g_status));
}

static void command(int id)
{
    (void)id;
}

int LabMayClose(int interactive)
{
    (void)interactive;
    return 1;
}

void LabDocumentActivate(int active)
{
    (void)active;
}

void LabDocumentDispose(void)
{
}

int main(void)
{
    if (!LabBegin("BatchMutator", 340, 100, g_menu)) {
        return 1;
    }
    if (find_volume("BatchWork", &g_work_root) &&
        childFolder(g_work_root, "BatchInput", 0, &g_input_dir) == noErr &&
        childFolder(g_work_root, "BatchOutput", 0, &g_output_dir) == noErr) {
        g_dirs_ok = 1;
    } else {
        snprintf(g_status, sizeof(g_status), "BatchWork folders not found");
    }
    LabRun((LabActions){
        .paint = drawWindow,
        .command = command,
        .idle = onIdle
    });
    return 0;
}
