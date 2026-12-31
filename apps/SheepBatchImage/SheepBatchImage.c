/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * Native Rust PowerPC batch image converter for Classic Mac OS 9.2.2.
 *
 * Strict thread ownership:
 *   - Application thread owns LabKit/SheepKit UI, File Manager (OwnedFile/
 *     Destination.h), and heap allocations (sheep_rt_alloc/sheep_rt_free).
 *   - MP tasks (when enabled and MPIsFullyInitialized()) compute only pure
 *     sheep_batch_filter_tile() slices over pre-allocated caller buffers, then
 *     post one reply to g_reply_q and end. Mac OS posts a separate message to
 *     g_ended_q when a task ends for any reason. The buffers and tile records
 *     belong to the tasks until every one of those messages has arrived.
 */
#include "LabKit.h"
#include "Platinum.h"
#include "Forks.h"
#include "Owned.h"
#include "gt_host_guard.h"
#include "RustAbi.h"
#include "sheep_batch_filter.h"
#include "batch_c_ref.h"
#include "batch_engine.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
    CmdChooseInput = 1,
    CmdChooseDest = 2,
    CmdToggleMp = 3,
    CmdConvert = 4,
    CmdCancel = 5,
    CmdStressCancel = 6
};

enum {
    kPowerPCCFragArch = 0x70777063u, /* 'pwpc' */
    kMaxBatchFiles = 16,
    kMaxFileBytes = 512u * 1024u,
    kSourceChangedErr = -31882
};

/* How long to wait, in ticks (60 per second), for a worker task to end. */
enum {
    kCancelWaitTicks = 60,      /* Pause after Cancel; idle time finishes the wait. */
    kQuitWaitTicks = 120,       /* Quit goes ahead after this. */
    kWorkerWaitTicks = 10 * 60, /* Then Mac OS is asked to end the task. */
    kStopWaitTicks = 120        /* Then the job is set aside for good. */
};

typedef SInt32 OSStatus;
typedef UInt32 ItemCount;
typedef UInt32 ByteCount;
typedef UInt32 OptionBits;
typedef struct OpaqueMPTaskID *MPTaskID;
typedef struct OpaqueMPQueueID *MPQueueID;
typedef OSStatus (*MpTaskProc)(void *parameter);

typedef Boolean (*FnMPIsFullyInitialized)(void);
typedef ItemCount (*FnMPProcessors)(void);
typedef OSStatus (*FnMPCreateTask)(MpTaskProc, void *, ByteCount, MPQueueID, void *, void *, OptionBits, MPTaskID *);
typedef OSStatus (*FnMPTerminateTask)(MPTaskID, OSStatus);
typedef void (*FnMPExit)(OSStatus);
typedef void (*FnMPYield)(void);
typedef MPTaskID (*FnMPCurrentTaskID)(void);
typedef OSStatus (*FnMPCreateQueue)(MPQueueID *);
typedef OSStatus (*FnMPDeleteQueue)(MPQueueID);
typedef OSStatus (*FnMPSetQueueReserve)(MPQueueID, ItemCount);
typedef OSStatus (*FnMPNotifyQueue)(MPQueueID, void *, void *, void *);
typedef OSStatus (*FnMPWaitOnQueue)(MPQueueID, void **, void **, void **, SInt32);

static struct {
    Boolean ok;
    FnMPIsFullyInitialized MPIsFullyInitialized;
    FnMPProcessors MPProcessors;
    FnMPCreateTask MPCreateTask;
    FnMPTerminateTask MPTerminateTask;
    FnMPExit MPExit;
    FnMPYield MPYield;
    FnMPCurrentTaskID MPCurrentTaskID;
    FnMPCreateQueue MPCreateQueue;
    FnMPDeleteQueue MPDeleteQueue;
    FnMPSetQueueReserve MPSetQueueReserve;
    FnMPNotifyQueue MPNotifyQueue;
    FnMPWaitOnQueue MPWaitOnQueue;
} g_mp;

typedef enum FileRunState {
    FilePending = 0,
    FileRunning,
    FileDone,
    FileRefused,
    FileCancelled
} FileRunState;

typedef struct BatchFile {
    FSSpec spec;
    OwnedFile src_owner;
    BatchInputSnapshot snap;
    uint8_t scan_owner_ok;
    char name[32];
    uint32_t expected_len;
    uint32_t expected_mtime;
    uint32_t width;
    uint32_t height;
    uint32_t out_crc;
    FileRunState state;
    char note[48];
} BatchFile;

static const LabItem menu[] = {
    {"Choose Input...", 'I', CmdChooseInput},
    {"Choose Dest...", 'D', CmdChooseDest},
    {"Use MP Workers", 'M', CmdToggleMp},
    {"Convert", 'R', CmdConvert},
    {"Cancel", '.', CmdCancel},
    {"Stress 100x Cancel", 'T', CmdStressCancel},
    {"Quit", 'Q', LabQuit},
    {0}
};

static BatchEngineState g_engine;
static MPQueueID g_reply_q = NULL; /* Written by workers. */
static MPQueueID g_ended_q = NULL; /* Written by Mac OS when a worker ends. */
static MPTaskID g_app_task = NULL;
static MPTaskID g_tasks[kBatchMaxTiles]; /* By tile, for the current job. */
static int g_stopping = 0; /* Mac OS has been asked to end the current job's tasks. */

static uint8_t *g_src_buf = NULL;
static uint8_t *g_dst_buf = NULL;
static int g_buffers_ready = 0;
static short g_win_w = 624;
static short g_win_h = 408;

static Folder g_input_dir = {0, 0};
static int g_input_valid = 0;
static char g_input_name[64] = "(none)";

static RestoreTarget g_dest;
static int g_dest_valid = 0;
static char g_dest_name[64] = "(none)";

static BatchFile g_files[kMaxBatchFiles];
static unsigned g_file_count = 0u;
static unsigned g_batch_idx = 0u;
static int g_batch_active = 0;
static int g_has_run = 0;
static int g_use_mp = 0;
static unsigned g_serial_next_tile = 0u;
static uint32_t g_serial_last_tick = 0u;

static uint32_t g_pixel_offset = 0u;
static uint32_t g_out_file_size = 0u;
static FSSpec g_final_spec;
static FSSpec g_tmp_spec;
static OwnedFile g_tmp_owner;
static int g_tmp_created = 0;

static unsigned g_done_ok = 0u;
static unsigned g_done_err = 0u;
static unsigned g_stress_runs = 0u;
static unsigned g_stress_ok = 0u;
static char g_status[128] = "Ready";

static int validOutputLeaf(const unsigned char *p)
{
    if (p == NULL || p[0] == 0 || p[0] > 31) {
        return 0;
    }
    for (unsigned i = 1u; i <= (unsigned)p[0]; ++i) {
        if (p[i] < 32 || p[i] == ':' || p[i] == '/') {
            return 0;
        }
    }
    return !(p[1] == '.' && (p[0] == 1 || (p[0] == 2 && p[2] == '.')));
}

static void pstr_to_cstr(ConstStr255Param pstr, char *cstr, size_t cap)
{
    size_t len;
    if (cstr == NULL || cap == 0u) {
        return;
    }
    if (pstr == NULL) {
        cstr[0] = '\0';
        return;
    }
    len = (size_t)pstr[0];
    if (len >= cap) {
        len = cap - 1u;
    }
    memcpy(cstr, pstr + 1, len);
    cstr[len] = '\0';
}

static void cstr_to_str63(const char *cstr, Str63 dst)
{
    size_t len = 0u;
    if (cstr != NULL) {
        len = strlen(cstr);
        if (len > 31u) {
            len = 31u;
        }
        memcpy(dst + 1, cstr, len);
    }
    dst[0] = (unsigned char)len;
}

static Boolean mpLookup(ConnectionID conn, const char *name, void **fn_out)
{
    Str255 pname;
    Ptr sym = NULL;
    SymClass cls = 0;
    gt_cstr_to_pstr(name, pname);
    if (FindSymbol(conn, pname, &sym, &cls) != noErr || sym == NULL) {
        return false;
    }
    *fn_out = (void *)sym;
    return true;
}

static void resolveMpLibrary(void)
{
    ConnectionID mp_conn = NULL;
    Ptr main_addr = NULL;
    Str255 err_name;

    memset(&g_mp, 0, sizeof(g_mp));
    if (GetSharedLibrary((ConstStr255Param)"\pMPLibrary", kPowerPCCFragArch, kReferenceCFrag,
                         &mp_conn, &main_addr, err_name) == noErr) {
        g_mp.ok =
            mpLookup(mp_conn, "_MPIsFullyInitialized", (void **)&g_mp.MPIsFullyInitialized) &&
            mpLookup(mp_conn, "MPProcessors", (void **)&g_mp.MPProcessors) &&
            mpLookup(mp_conn, "MPCreateTask", (void **)&g_mp.MPCreateTask) &&
            mpLookup(mp_conn, "MPTerminateTask", (void **)&g_mp.MPTerminateTask) &&
            mpLookup(mp_conn, "MPExit", (void **)&g_mp.MPExit) &&
            mpLookup(mp_conn, "MPYield", (void **)&g_mp.MPYield) &&
            mpLookup(mp_conn, "MPCurrentTaskID", (void **)&g_mp.MPCurrentTaskID) &&
            mpLookup(mp_conn, "MPCreateQueue", (void **)&g_mp.MPCreateQueue) &&
            mpLookup(mp_conn, "MPDeleteQueue", (void **)&g_mp.MPDeleteQueue) &&
            mpLookup(mp_conn, "MPSetQueueReserve", (void **)&g_mp.MPSetQueueReserve) &&
            mpLookup(mp_conn, "MPNotifyQueue", (void **)&g_mp.MPNotifyQueue) &&
            mpLookup(mp_conn, "MPWaitOnQueue", (void **)&g_mp.MPWaitOnQueue);
    }
    if (g_mp.ok && !g_mp.MPIsFullyInitialized()) {
        g_mp.ok = false;
    }
    if (g_mp.ok) {
        g_app_task = g_mp.MPCurrentTaskID();
    }
}

/* Where a Rust panic in the filter ends up. ExitToShell may only be called on
   the application thread, so a worker ends just its own task, without a reply.
   The exit status tells the application why. In Serial mode the filter runs on
   the application thread, and a panic still quits the application. */
void sheep_batch_abort(void)
{
    if (g_mp.ok && g_mp.MPCurrentTaskID() != g_app_task) {
        g_mp.MPExit(BATCH_ERR_PANIC);
    }
    sheep_rt_abort();
}

#ifdef BATCH_FAULTS
#include "batch_faults.h" /* Test build only; see docs/batch-image-converter.md. */
#define FAULT_TEST(...) __VA_ARGS__
#else
#define FAULT_TEST(...) /* The released application contains none of these. */
#endif

/* Pure compute MP worker: zero allocation, zero File Manager, zero Toolbox UI.
   It only reads the tile record. The application thread writes to it. */
static OSStatus mp_tile_worker(void *arg)
{
    const BatchTileTask *t = (const BatchTileTask *)arg;
    int32_t rc;
    FAULT_TEST(batch_fault_in_worker(t));
    rc = sheep_batch_filter_tile(
        t->src, t->src_len,
        t->dst, t->dst_len,
        t->width, t->tile_rows, t->stride);
    (void)g_mp.MPNotifyQueue(
        g_reply_q,
        (void *)(uintptr_t)t->job_id,
        (void *)(uintptr_t)t->tile_idx,
        (void *)(uintptr_t)(intptr_t)rc);
    g_mp.MPExit(0);
    return 0;
}

static void cleanupOwnedTemp(void)
{
    if (g_tmp_created) {
        (void)deleteOwned(&g_tmp_owner, &g_tmp_spec);
        g_tmp_created = 0;
    }
}

static int openQueue(MPQueueID *q)
{
    if (*q == NULL) {
        if (g_mp.MPCreateQueue(q) != noErr) {
            *q = NULL;
            return 0;
        }
        /* Room set aside now cannot run out when a worker needs to report. */
        (void)g_mp.MPSetQueueReserve(*q, kBatchMaxTiles);
    }
    return 1;
}

static int openQueues(void)
{
    return openQueue(&g_reply_q) && openQueue(&g_ended_q);
}

/* Starts one task per tile and returns how many started. */
static uint32_t startWorkers(void)
{
    uint32_t started = 0u;
    while (started < g_engine.tiles_total) {
        BatchTileTask *t = &g_engine.tiles[started];
        if (g_mp.MPCreateTask(mp_tile_worker, t, 64 * 1024, g_ended_q,
                              (void *)(uintptr_t)t->job_id,
                              (void *)(uintptr_t)t->tile_idx, 0, &g_tasks[started]) != noErr) {
            break;
        }
        ++started;
    }
    g_stopping = 0;
    batch_engine_mark_dispatched(&g_engine, started);
    return started;
}

/* Records every waiting message and returns the job's outcome, if any. A worker
   replies before it ends, so after taking a termination message the replies are
   read again. Otherwise a reply that arrived in between would look missing. */
static int collectMessages(void)
{
    int outcome = kBatchJobPending;
    if (!g_mp.ok || g_reply_q == NULL || g_ended_q == NULL) {
        return outcome;
    }
    for (;;) {
        void *job = NULL, *tile = NULL, *status = NULL;
        void *r1 = NULL, *r2 = NULL, *r3 = NULL;
        int settled = kBatchJobPending;
        int ended = g_mp.MPWaitOnQueue(g_ended_q, &job, &tile, &status,
                                       0 /* kDurationImmediate */) == noErr;
        while (g_mp.MPWaitOnQueue(g_reply_q, &r1, &r2, &r3, 0) == noErr) {
            (void)batch_engine_on_completion(&g_engine, (uint32_t)(uintptr_t)r1,
                                             (uint32_t)(uintptr_t)r2,
                                             (int32_t)(intptr_t)r3, NULL);
        }
        if (!ended) {
            return outcome;
        }
        (void)batch_engine_on_termination(&g_engine, (uint32_t)(uintptr_t)job,
                                          (uint32_t)(uintptr_t)tile,
                                          (int32_t)(intptr_t)status, &settled);
        if (settled != kBatchJobPending) {
            outcome = settled;
        }
    }
}

/* Waits for a cancelled job's workers to end, but never longer than `ticks`. */
static void waitForWorkers(uint32_t ticks)
{
    uint32_t start = (uint32_t)TickCount();
    for (;;) {
        (void)collectMessages();
        if (g_engine.in_flight_tasks == 0u || g_engine.quarantined ||
            (uint32_t)TickCount() - start >= ticks) {
            return;
        }
        g_mp.MPYield();
    }
}

static void folderName(Folder dir, char *out, size_t cap)
{
    CInfoPBRec pb;
    Str255 n;
    if (catalog(dir.vol, dir.id, n, -1, &pb) != noErr) {
        snprintf(out, cap, "(unavailable)");
        return;
    }
    pstr_to_cstr(n, out, cap);
}

static int compareFileNames(const void *a, const void *b)
{
    return strcmp(((const BatchFile *)a)->name, ((const BatchFile *)b)->name);
}

static void scanInputFolder(void)
{
    g_file_count = 0u;
    if (!g_input_valid) {
        snprintf(g_input_name, sizeof(g_input_name), "(none)");
        return;
    }
    folderName(g_input_dir, g_input_name, sizeof(g_input_name));
    for (short idx = 1; idx <= 64 && g_file_count < kMaxBatchFiles; ++idx) {
        Str255 n;
        CInfoPBRec pb;
        OSErr e = catalog(g_input_dir.vol, g_input_dir.id, n, idx, &pb);
        if (e != noErr) {
            break;
        }
        if (is_directory(&pb) || !validOutputLeaf(n)) {
            continue;
        }
        BatchFile *f = &g_files[g_file_count++];
        memset(f, 0, sizeof(*f));
        f->spec.vRefNum = g_input_dir.vol;
        f->spec.parID = g_input_dir.id;
        memcpy(f->spec.name, n, (size_t)n[0] + 1u);
        pstr_to_cstr(n, f->name, sizeof(f->name));
        f->expected_len = (uint32_t)pb.hFileInfo.ioFlLgLen;
        f->expected_mtime = (uint32_t)pb.hFileInfo.ioFlMdDat;
        f->scan_owner_ok = (rememberFile(&f->src_owner, &f->spec) == noErr) ? 1u : 0u;
        f->snap.vol = (uint32_t)(uint16_t)f->spec.vRefNum;
        f->snap.par_id = (uint32_t)f->spec.parID;
        f->snap.file_id = (uint32_t)f->src_owner.id;
        f->snap.len = f->expected_len;
        f->snap.mtime = f->expected_mtime;
        f->snap.valid = f->scan_owner_ok;
        f->state = FilePending;
        snprintf(f->note, sizeof(f->note), "Pending (%lu B)", (unsigned long)f->expected_len);
    }
    if (g_file_count > 1u) {
        qsort(g_files, g_file_count, sizeof(BatchFile), compareFileNames);
    }
}

static Boolean findNamedVolumeRoot(const char *target_name, Folder *out_root)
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
        if ((size_t)vname[0] == tlen && memcmp(vname + 1, target_name, tlen) == 0) {
            out_root->vol = pb.volumeParam.ioVRefNum;
            out_root->id = 2L;
            return true;
        }
    }
    return false;
}

static void autoDiscoverDefaults(void)
{
    Folder base = {0, 0};
    Folder sub = {0, 0};

    if (findNamedVolumeRoot("BatchWork", &base)) {
        if (childFolder(base, "BatchInput", 0, &sub) == noErr) {
            g_input_dir = sub;
            g_input_valid = 1;
        }
        if (childFolder(base, "BatchOutput", 0, &sub) == noErr &&
            inspectDestination(sub, &g_dest) == noErr) {
            g_dest_valid = 1;
            pstr_to_cstr(g_dest.name, g_dest_name, sizeof(g_dest_name));
        }
    }
    if ((!g_input_valid || !g_dest_valid) && appFolder(&base) == noErr) {
        if (!g_input_valid && childFolder(base, "BatchInput", 0, &sub) == noErr) {
            g_input_dir = sub;
            g_input_valid = 1;
        }
        if (!g_dest_valid && childFolder(base, "BatchOutput", 0, &sub) == noErr &&
            inspectDestination(sub, &g_dest) == noErr) {
            g_dest_valid = 1;
            pstr_to_cstr(g_dest.name, g_dest_name, sizeof(g_dest_name));
        }
    }
    scanInputFolder();
}

static void syncControls(void)
{
    int stuck = g_engine.quarantined;
    int busy = g_batch_active || g_engine.active || g_engine.in_flight_tasks > 0u;
    LabEnable(CmdChooseInput, !busy);
    LabEnable(CmdChooseDest, !busy);
    LabEnable(CmdToggleMp, !busy && g_mp.ok);
    LabSet(CmdToggleMp, g_use_mp ? 1 : 0);
    LabTitle(CmdConvert, g_has_run ? "Retry" : "Convert");
    LabEnable(CmdConvert, !busy && g_buffers_ready &&
              g_input_valid && g_dest_valid && g_file_count > 0u);
    LabEnable(CmdCancel, busy && !stuck);
    LabEnable(CmdStressCancel, !busy && g_buffers_ready);
    LabRefresh();
}

static void makeOutputSpec(const BatchFile *f, FSSpec *out_spec)
{
    char stem[24];
    char final_cstr[48];
    size_t len = strlen(f->name);
    if (len > 4u && strcmp(f->name + len - 4u, ".bmp") == 0) {
        len -= 4u;
    } else if (len > 4u && strcmp(f->name + len - 4u, ".BMP") == 0) {
        len -= 4u;
    }
    if (len > 23u) {
        len = 23u;
    }
    memcpy(stem, f->name, len);
    stem[len] = '\0';
    snprintf(final_cstr, sizeof(final_cstr), "%s_out.bmp", stem);
    out_spec->vRefNum = g_dest.folder.vol;
    out_spec->parID = g_dest.folder.id;
    cstr_to_str63(final_cstr, out_spec->name);
}

static void failCurrentFile(const char *reason)
{
    BatchFile *f = &g_files[g_batch_idx];
    FAULT_TEST(batch_fault_log("%s: %s", f->name, reason));
    f->state = FileRefused;
    snprintf(f->note, sizeof(f->note), "%s", reason);
    ++g_done_err;
    cleanupOwnedTemp();
    ++g_batch_idx;
}

static const char *failureText(int32_t error)
{
    switch (error) {
    case BATCH_ERR_PANIC: return "Failed: filter crashed";
    case BATCH_ERR_LOST: return "Failed: worker gave no result";
    case BATCH_ERR_START: return "Failed: could not start workers";
    case BATCH_ERR_STUCK: return "Failed: worker stopped responding";
    default: return "Refused: tile error";
    }
}

/* Gives up on a job whose workers should have ended long ago. A worker stuck in
   a loop never ends by itself, and no other file can be converted until it has.
   MPTerminateTask only asks. The buffers are used again only after Mac OS has
   confirmed with a termination message that the worker ended. A worker holds no
   memory or locks of its own, but ending one in the middle of its reply, inside
   MPNotifyQueue, is untested on Mac OS. */
static void stopWorkers(void)
{
    g_stopping = 1;
    batch_engine_fail(&g_engine, BATCH_ERR_STUCK);
    g_engine.wait_armed = 0u;
    FAULT_TEST(if (batch_fault_refuses_to_stop()) return);
    for (uint32_t i = 0u; i < g_engine.tiles_total; ++i) {
        if (g_engine.tiles[i].dispatched && !g_engine.tiles[i].terminated) {
            (void)g_mp.MPTerminateTask(g_tasks[i], BATCH_ERR_STUCK);
        }
    }
}

/* A worker never ended and may still write to the buffers, so nothing here can
   use them again. Quitting ends the worker, and reopening starts fresh. */
static void setJobAside(void)
{
    batch_engine_quarantine(&g_engine);
    FAULT_TEST(batch_fault_log_pulse("quarantined"));
    if (g_batch_active) {
        failCurrentFile(failureText(BATCH_ERR_STUCK));
        g_batch_active = 0;
    }
    snprintf(g_status, sizeof(g_status),
             "A worker stopped responding. Quit and reopen to convert more.");
    syncControls();
}

static void startNextFile(void);

static void publishCompletedFile(void)
{
    BatchFile *f = &g_files[g_batch_idx];
    CInfoPBRec pb;
    OSErr e;
    short ref = 0;
    char tmp_cstr[32];

    e = checkDestination(&g_dest);
    if (e != noErr) {
        failCurrentFile("Refused: dest changed/locked");
        startNextFile();
        return;
    }
    e = checkFileOwner(&f->src_owner, &f->spec);
    if (!batch_publish_gate(
            1,
            (e == noErr && fileInfo(&f->spec, &pb) == noErr &&
             batch_snapshot_unchanged(&f->snap, (uint32_t)(uint16_t)f->spec.vRefNum,
                                      (uint32_t)f->spec.parID, (uint32_t)pb.hFileInfo.ioDirID,
                                      (uint32_t)pb.hFileInfo.ioFlLgLen,
                                      (uint32_t)pb.hFileInfo.ioFlMdDat)),
            fileInfo(&g_final_spec, &pb) != fnfErr)) {
        if (e != noErr || fileInfo(&f->spec, &pb) != noErr ||
            !batch_snapshot_unchanged(&f->snap, (uint32_t)(uint16_t)f->spec.vRefNum,
                                      (uint32_t)f->spec.parID, (uint32_t)pb.hFileInfo.ioDirID,
                                      (uint32_t)pb.hFileInfo.ioFlLgLen,
                                      (uint32_t)pb.hFileInfo.ioFlMdDat)) {
            failCurrentFile("Refused: source changed");
        } else {
            failCurrentFile("Refused: dest exists");
        }
        startNextFile();
        return;
    }

    g_tmp_spec = g_final_spec;
    snprintf(tmp_cstr, sizeof(tmp_cstr), "BatchTmp %08lx.part", (unsigned long)TickCount());
    cstr_to_str63(tmp_cstr, g_tmp_spec.name);

    e = FSpCreate(&g_tmp_spec, 'SbI1', 'BMPf', smSystemScript);
    if (e != noErr) {
        failCurrentFile("Err: temp create");
        startNextFile();
        return;
    }
    e = rememberFile(&g_tmp_owner, &g_tmp_spec);
    if (e != noErr) {
        (void)FSpDelete(&g_tmp_spec);
        failCurrentFile("Err: temp owner");
        startNextFile();
        return;
    }
    g_tmp_created = 1;
    e = FSpOpenDF(&g_tmp_spec, fsWrPerm, &ref);
    if (e == noErr) {
        e = writeExact(ref, g_dst_buf, (LONGINT)g_out_file_size);
    }
    e = closeRef(&ref, e);
    if (e == noErr) {
        e = renameOwned(&g_tmp_owner, &g_tmp_spec, g_final_spec.name);
    }
    if (e != noErr) {
        failCurrentFile("Err: atomic publish");
        startNextFile();
        return;
    }
    g_tmp_created = 0;

    f->out_crc = sheep_batch_crc32(g_dst_buf, g_out_file_size);
    f->state = FileDone;
    snprintf(f->note, sizeof(f->note), "Done %lux%lu crc=%08lx",
             (unsigned long)f->width, (unsigned long)f->height, (unsigned long)f->out_crc);
    FAULT_TEST(batch_fault_log("%s: Done", f->name));
    ++g_done_ok;
    ++g_engine.jobs_completed;
    ++g_batch_idx;
    startNextFile();
}

static void startNextFile(void)
{
    if (!batch_engine_can_reclaim(&g_engine)) {
        return;
    }
    while (g_batch_idx < g_file_count && g_batch_active) {
        BatchFile *f = &g_files[g_batch_idx];
        CInfoPBRec pb;
        OSErr e;
        short ref = 0;
        uint32_t w = 0u, h = 0u, stride = 0u, px_off = 0u;
        uint8_t top_down = 0u;
        uint32_t cw = 0u, ch = 0u, cstride = 0u, cpx = 0u;
        uint8_t ctd = 0u;
        int32_t rc;

        if (checkDestination(&g_dest) != noErr) {
            failCurrentFile("Refused: dest locked/changed");
            continue;
        }
        e = fileInfo(&f->spec, &pb);
        if (e != noErr || is_directory(&pb)) {
            failCurrentFile("Refused: missing input");
            continue;
        }
        if (!f->scan_owner_ok ||
            checkFileOwner(&f->src_owner, &f->spec) != noErr ||
            !batch_snapshot_unchanged(&f->snap, (uint32_t)(uint16_t)f->spec.vRefNum,
                                      (uint32_t)f->spec.parID, (uint32_t)pb.hFileInfo.ioDirID,
                                      (uint32_t)pb.hFileInfo.ioFlLgLen,
                                      (uint32_t)pb.hFileInfo.ioFlMdDat)) {
            failCurrentFile("Refused: source changed");
            continue;
        }
        if (f->expected_len < BATCH_BMP_HEADER_SIZE || f->expected_len > kMaxFileBytes) {
            failCurrentFile("Refused: size out of range");
            continue;
        }

        makeOutputSpec(f, &g_final_spec);
        if (fileInfo(&g_final_spec, &pb) != fnfErr) {
            failCurrentFile("Refused: dest collision");
            continue;
        }

        e = FSpOpenDF(&f->spec, fsRdPerm, &ref);
        if (e == noErr) {
            e = readExact(ref, g_src_buf, (LONGINT)f->expected_len);
        }
        e = closeRef(&ref, e);
        if (e != noErr) {
            failCurrentFile("Refused: read error");
            continue;
        }

        rc = sheep_batch_parse_bmp_header(
            g_src_buf, f->expected_len, f->expected_len,
            &w, &h, &stride, &px_off, &top_down);
        if (rc != BATCH_OK ||
            batch_c_ref_parse_bmp(g_src_buf, f->expected_len, f->expected_len,
                                  &cw, &ch, &cstride, &cpx, &ctd) != BATCH_OK ||
            w != cw || h != ch || stride != cstride || px_off != cpx) {
            failCurrentFile("Refused: invalid BMP");
            continue;
        }
        if (BATCH_BMP_HEADER_SIZE + stride * h > kMaxFileBytes) {
            failCurrentFile("Refused: buffer cap");
            continue;
        }

        rc = sheep_batch_write_bmp_header(
            g_dst_buf, kMaxFileBytes, w, h, top_down, &g_out_file_size);
        if (rc != BATCH_OK) {
            failCurrentFile("Refused: header write");
            continue;
        }

        uint32_t target_tiles = (g_use_mp && g_mp.ok) ? kBatchDefaultWorkers : kBatchMaxTiles;
        rc = batch_engine_plan_tiles(
            &g_engine,
            g_src_buf + px_off,
            f->expected_len - px_off,
            g_dst_buf + BATCH_BMP_HEADER_SIZE,
            kMaxFileBytes - BATCH_BMP_HEADER_SIZE,
            w,
            h,
            stride,
            target_tiles);
        if (rc != BATCH_OK) {
            failCurrentFile("Refused: tile plan");
            continue;
        }

        f->width = w;
        f->height = h;
        f->state = FileRunning;
        FAULT_TEST(batch_fault_choose(f->name));
        g_pixel_offset = px_off;
        snprintf(f->note, sizeof(f->note), "Running %lux%lu...", (unsigned long)w, (unsigned long)h);

        if (g_use_mp && g_mp.ok) {
            if (!openQueues()) {
                g_engine.active = 0u;
                failCurrentFile("Err: MPCreateQueue");
                continue;
            }
            if (startWorkers() < g_engine.tiles_total) {
                batch_engine_fail(&g_engine, BATCH_ERR_START);
                if (g_engine.in_flight_tasks > 0u) {
                    return; /* onIdle settles the file when they have ended. */
                }
                failCurrentFile(failureText(BATCH_ERR_START));
                continue;
            }
            snprintf(g_status, sizeof(g_status), "MP Job #%lu: %s (%lu tiles)",
                     (unsigned long)g_engine.current_job_id, f->name,
                     (unsigned long)g_engine.tiles_total);
            return;
        } else {
            g_serial_next_tile = 0u;
            g_serial_last_tick = 0u;
            snprintf(g_status, sizeof(g_status), "Serial Job #%lu: %s (%lu tiles)",
                     (unsigned long)g_engine.current_job_id, f->name,
                     (unsigned long)g_engine.tiles_total);
            return;
        }
    }

    if (g_batch_idx >= g_file_count) {
        g_batch_active = 0;
        snprintf(g_status, sizeof(g_status), "Finished: %u converted, %u refused",
                 g_done_ok, g_done_err);
    }
}

static void cancelBatch(void)
{
    if (g_engine.quarantined ||
        (!g_batch_active && !g_engine.active && g_engine.in_flight_tasks == 0u)) {
        return;
    }
    batch_engine_begin_cancel(&g_engine);
    cleanupOwnedTemp();
    if (g_batch_idx < g_file_count && g_files[g_batch_idx].state == FileRunning) {
        g_files[g_batch_idx].state = FileCancelled;
        snprintf(g_files[g_batch_idx].note, sizeof(g_files[g_batch_idx].note), "Cancelled");
    }
    g_batch_active = 0;
    waitForWorkers(kCancelWaitTicks);
    snprintf(g_status, sizeof(g_status),
             "Cancelled (job=%lu in_flight=%lu stale=%lu)",
             (unsigned long)g_engine.current_job_id,
             (unsigned long)g_engine.in_flight_tasks,
             (unsigned long)g_engine.stale_discarded);
    syncControls();
}

static void runStress100Cancels(void)
{
    uint32_t w = 17u, h = 16u;
    uint32_t stride = sheep_batch_row_stride(w);
    uint32_t px_len = stride * h;
    uint32_t ok_cycles = 0u;
    int use_mp = (g_use_mp && g_mp.ok);

    if (!g_buffers_ready || !batch_engine_can_reclaim(&g_engine)) {
        return;
    }
    if (use_mp && !openQueues()) {
        snprintf(g_status, sizeof(g_status), "Stress fail: MPCreateQueue");
        syncControls();
        return;
    }
    for (uint32_t i = 0u; i < px_len; ++i) {
        g_src_buf[i] = (uint8_t)((i * 31u + 7u) & 0xFFu);
    }

    for (unsigned iter = 0u; iter < 100u; ++iter) {
        if (batch_engine_plan_tiles(&g_engine, g_src_buf, px_len, g_dst_buf, px_len, w, h, stride, 4u) != BATCH_OK) {
            break;
        }
        if (use_mp) {
            (void)startWorkers();
        } else {
            batch_engine_mark_dispatched(&g_engine, g_engine.tiles_total);
        }

        batch_engine_begin_cancel(&g_engine);

        if (use_mp) {
            waitForWorkers(kWorkerWaitTicks);
        } else {
            for (uint32_t t = 0u; t < g_engine.tiles_total; ++t) {
                BatchTileTask *task = &g_engine.tiles[t];
                (void)batch_engine_on_completion(&g_engine, task->job_id, task->tile_idx, BATCH_OK, NULL);
                (void)batch_engine_on_termination(&g_engine, task->job_id, task->tile_idx, BATCH_OK, NULL);
            }
        }
        if (g_engine.in_flight_tasks == 0u && g_engine.cancelling == 0u) {
            ++ok_cycles;
        }
    }

    ++g_stress_runs;
    g_stress_ok = ok_cycles;
    snprintf(g_status, sizeof(g_status),
             "Stress 100x cancel: %lu/100 drained (stale=%lu live_allocs=%lu)",
             (unsigned long)ok_cycles,
             (unsigned long)g_engine.stale_discarded,
             sheep_rt_live_allocs());
    syncControls();
}

static unsigned onIdle(void)
{
    if (g_engine.quarantined || (!g_batch_active && g_engine.in_flight_tasks == 0u)) {
        return 30u;
    }

    if (g_use_mp && g_mp.ok) {
        uint32_t running = g_engine.in_flight_tasks;
        uint32_t done = g_engine.tiles_done;
        int outcome = collectMessages();
        if (outcome == kBatchJobReady) {
            publishCompletedFile();
            syncControls();
        } else if (outcome == kBatchJobFailed) {
            FAULT_TEST(if (g_stopping) batch_fault_log_pulse("stopped"));
            failCurrentFile(failureText(g_engine.last_error));
            startNextFile();
            syncControls();
        } else if (batch_engine_wait_expired(&g_engine, (uint32_t)TickCount(),
                                             g_stopping ? kStopWaitTicks : kWorkerWaitTicks)) {
            if (g_stopping) {
                setJobAside();
                return 30u;
            }
            stopWorkers();
        } else if (g_engine.in_flight_tasks == 0u) {
            syncControls(); /* A cancelled job has settled. */
        } else if (g_engine.in_flight_tasks != running || g_engine.tiles_done != done) {
            LabRefresh();
        }
        return (g_batch_active || g_engine.in_flight_tasks > 0u) ? 1u : 30u;
    }

    /* Serial mode: pace at least 3 ticks between tiles so updateEvt repaints
       never starve WaitNextEvent sleep, Cancel/Quit, or background apps. */
    if (g_batch_active && g_engine.active && g_serial_next_tile < g_engine.tiles_total) {
        uint32_t now = (uint32_t)TickCount();
        if (g_serial_last_tick != 0u && (uint32_t)(now - g_serial_last_tick) < 3u) {
            return (unsigned)(3u - (uint32_t)(now - g_serial_last_tick));
        }
        g_serial_last_tick = now;
        BatchTileTask *t = &g_engine.tiles[g_serial_next_tile++];
        int32_t rc;
        int outcome = kBatchJobPending;
        batch_engine_mark_dispatched(&g_engine, 1u);
        rc = sheep_batch_filter_tile(
            t->src, t->src_len, t->dst, t->dst_len,
            t->width, t->tile_rows, t->stride);
        /* The call has returned, so the tile has both replied and ended. */
        (void)batch_engine_on_completion(&g_engine, t->job_id, t->tile_idx, rc, NULL);
        (void)batch_engine_on_termination(&g_engine, t->job_id, t->tile_idx, BATCH_OK, &outcome);
        if (outcome == kBatchJobFailed) {
            failCurrentFile("Refused: serial tile error");
            startNextFile();
        } else if (outcome == kBatchJobReady) {
            publishCompletedFile();
        }
        syncControls();
        return 3u;
    }
    return 30u;
}

static void drawWindow(void)
{
    char line[160];
    unsigned long surfaceColor = LabSurface();
    unsigned long textColor = LabText();
    unsigned long sr = (surfaceColor >> 16) & 0xFFu;
    unsigned long sg = (surfaceColor >> 8) & 0xFFu;
    unsigned long sb = surfaceColor & 0xFFu;
    int darkSurface = (sr * 299u + sg * 587u + sb * 114u) < 128000u;
    unsigned long okColor = darkSurface ? 0x5CD6A8UL : (unsigned long)grape;
    unsigned long errColor = darkSurface ? 0xFF7A7AUL : 0x992222UL;
    Rect bar;

    boxFill(0, 0, g_win_w, g_win_h, surfaceColor);
    font(15, bold, textColor);
    label(16, 22, "SheepBatchImage (Rust PPC)");

    font(11, bold, (g_use_mp && g_mp.ok) ? okColor : textColor);
    snprintf(line, sizeof(line), "Mode: %s | Host: %s",
             (g_use_mp && g_mp.ok) ? "MP Workers" : "Serial",
             gt_host_present() ? "SheepStation" : "Classic");
    label(360, 22, line);

    font(11, normal, textColor);
    snprintf(line, sizeof(line), "Input: %-20s (%u files)   Dest: %s",
             g_input_name, g_file_count, g_dest_name);
    label(16, 42, line);

    for (unsigned i = 0u; i < 8u; ++i) {
        int y = 68 + (int)i * 22;
        if (i < g_file_count) {
            const BatchFile *f = &g_files[i];
            unsigned long col = (f->state == FileDone) ? okColor :
                                (f->state == FileRefused || f->state == FileCancelled) ? errColor : textColor;
            font(11, bold, col);
            label(16, y, f->name);
            font(11, normal, col);
            label(220, y, f->note);
        } else if (i == 0u && g_file_count == 0u) {
            font(11, normal, textColor);
            label(16, y, "No files found. Choose Input and writable Dest folders.");
        }
    }
    if (g_file_count > 8u) {
        font(11, normal, textColor);
        snprintf(line, sizeof(line), "+%u more file(s) in queue", g_file_count - 8u);
        label(16, 242, line);
    }

    /* Progress bar */
    SetRect(&bar, 16, 256, 608, 272);
    color(textColor);
    FrameRect(&bar);
    if (g_engine.tiles_total > 0u) {
        uint32_t done = g_engine.tiles_done;
        if (done > g_engine.tiles_total) {
            done = g_engine.tiles_total;
        }
        int fill_w = (int)((590u * done) / g_engine.tiles_total);
        if (fill_w > 0) {
            boxFill(17, 257, fill_w, 14, okColor);
        }
    }

    font(11, bold, textColor);
    label(16, 294, g_status);

    font(11, normal, textColor);
    snprintf(line, sizeof(line),
             "Job #%lu | Tiles %lu/%lu | In-flight %lu | Stale %lu | Cancels %lu | Live allocs %lu",
             (unsigned long)g_engine.current_job_id,
             (unsigned long)g_engine.tiles_done,
             (unsigned long)g_engine.tiles_total,
             (unsigned long)g_engine.in_flight_tasks,
             (unsigned long)g_engine.stale_discarded,
             (unsigned long)g_engine.cancel_count,
             sheep_rt_live_allocs());
    label(16, 316, line);

    if (g_stress_runs > 0u) {
        snprintf(line, sizeof(line), "Cancel Stress Runs: %u (last=%u/100)",
                 g_stress_runs, g_stress_ok);
        label(16, 338, line);
    }
}

static void command(int id)
{
    if (id == CmdChooseInput) {
        Folder picked;
        if (chooseFolder(&picked, "Choose Input BMP Folder") == noErr) {
            g_input_dir = picked;
            g_input_valid = 1;
            scanInputFolder();
            snprintf(g_status, sizeof(g_status), "Loaded %u input files", g_file_count);
        }
    } else if (id == CmdChooseDest) {
        Folder picked;
        RestoreTarget cand;
        OSErr e = chooseFolder(&picked, "Choose Writable Output Folder");
        if (e == noErr) {
            e = inspectDestination(picked, &cand);
            if (e == noErr) {
                g_dest = cand;
                g_dest_valid = 1;
                pstr_to_cstr(g_dest.name, g_dest_name, sizeof(g_dest_name));
                snprintf(g_status, sizeof(g_status), "Destination: %s", g_dest_name);
            } else {
                snprintf(g_status, sizeof(g_status), "Refused destination (err=%d)", (int)e);
            }
        }
    } else if (id == CmdToggleMp) {
        if (g_mp.ok) {
            g_use_mp = !g_use_mp;
            snprintf(g_status, sizeof(g_status), "Mode switched to %s",
                     g_use_mp ? "MP Workers" : "Serial");
        }
    } else if (id == CmdConvert) {
        if (!g_batch_active && batch_engine_can_reclaim(&g_engine) &&
            g_buffers_ready && g_input_valid && g_dest_valid) {
            scanInputFolder();
            g_has_run = 1;
            g_batch_idx = 0u;
            g_done_ok = 0u;
            g_done_err = 0u;
            g_batch_active = (g_file_count > 0u) ? 1 : 0;
            if (g_batch_active) {
                startNextFile();
            } else {
                snprintf(g_status, sizeof(g_status), "No valid files in input");
            }
        }
    } else if (id == CmdCancel) {
        cancelBatch();
    } else if (id == CmdStressCancel) {
        runStress100Cancels();
    }
    syncControls();
}

static void onKey(int character)
{
    if (character == 0x1B) { /* Esc */
        command(CmdCancel);
    }
}

/* Always agrees, because refusing would also stop Shut Down. Workers that are
   still running after Cancel's wait are asked to end first. If one does not end
   in time, quitting goes ahead and leaves it to Mac OS. */
int LabMayClose(int interactive)
{
    (void)interactive;
    FAULT_TEST(batch_fault_log("asked to quit"));
    cancelBatch();
    if (g_engine.in_flight_tasks > 0u && !g_engine.quarantined) {
        if (!g_stopping) {
            stopWorkers();
        }
        waitForWorkers(kQuitWaitTicks);
        FAULT_TEST(batch_fault_log_pulse("quit"));
    }
    return 1;
}

void LabDocumentActivate(int active)
{
    (void)active;
}

void LabDocumentDispose(void)
{
    FAULT_TEST(batch_fault_log("quitting"));
    cleanupOwnedTemp();
    /* While a worker may still be running, its buffers and queues stay as they
       are. LabMayClose has already asked it to end and waited. */
    if (batch_engine_can_reclaim(&g_engine)) {
        if (g_src_buf != NULL) {
            sheep_rt_free(g_src_buf);
            g_src_buf = NULL;
        }
        if (g_dst_buf != NULL) {
            sheep_rt_free(g_dst_buf);
            g_dst_buf = NULL;
        }
        if (g_reply_q != NULL) {
            (void)g_mp.MPDeleteQueue(g_reply_q);
            g_reply_q = NULL;
        }
        if (g_ended_q != NULL) {
            (void)g_mp.MPDeleteQueue(g_ended_q);
            g_ended_q = NULL;
        }
        g_buffers_ready = 0;
    }
}

static void *batch_rt_alloc_cb(unsigned long size, unsigned long align, void *ctx)
{
    (void)ctx;
    return sheep_rt_alloc(size, align);
}

static void batch_rt_free_cb(void *ptr, void *ctx)
{
    (void)ctx;
    sheep_rt_free(ptr);
}

int main(void)
{
    batch_engine_init(&g_engine);
    resolveMpLibrary();
    g_use_mp = g_mp.ok ? 1 : 0;

    if (!LabBeginSized("SheepBatchImage", &g_win_w, &g_win_h, 624, 408, menu)) {
        return 1;
    }
    if (!LabButton(CmdChooseInput, "Choose Input", 16, 372, 108) ||
        !LabButton(CmdChooseDest, "Choose Dest", 132, 372, 104) ||
        !LabCheck(CmdToggleMp, "MP Workers", 246, 374, 100) ||
        !LabButton(CmdConvert, "Convert", 356, 372, 82) ||
        !LabButton(CmdCancel, "Cancel", 446, 372, 72) ||
        !LabButton(CmdStressCancel, "Stress", 526, 372, 82)) {
        return 1;
    }

    g_buffers_ready = batch_alloc_work_buffers(
        batch_rt_alloc_cb, batch_rt_free_cb, NULL,
        kMaxFileBytes, &g_src_buf, &g_dst_buf);
    if (!g_buffers_ready) {
        snprintf(g_status, sizeof(g_status), "Low memory: pre-allocation refused");
    }

    autoDiscoverDefaults();
    if (g_buffers_ready && g_file_count > 0u) {
        snprintf(g_status, sizeof(g_status), "Ready: %u input file(s), %s",
                 g_file_count, g_use_mp ? "MP Workers ON" : "Serial");
    }
    FAULT_TEST(batch_fault_begin());
    syncControls();
    LabRun((LabActions){
        .paint = drawWindow,
        .command = command,
        .key = onKey,
        .idle = onIdle
    });
    return 0;
}
