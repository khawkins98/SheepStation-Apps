/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * Makes workers fail on purpose, so tests/batch_image_guest.py can check how
 * SheepBatchImage recovers. Only `make batch-image-faults` includes this file.
 *
 * The input's name picks what its first worker does:
 *   noreply    ends without replying
 *   panic      panics in the Rust filter
 *   repeat     replies three times
 *   spin       loops forever and uses all the time it can get
 *   busyhang   like spin, but this build does not ask Mac OS to end it
 *   hang       like busyhang, but sleeps 10 ms in each turn of its loop
 * A digit in the name limits the fault to that launch of the application, so
 * spin2 loops only the second time.
 *
 * The last three count in system memory, which outlives this application. The
 * count shows whether the worker still runs, even after a relaunch. Results go
 * to Faults.txt on the BatchWork volume.
 */
#ifndef SHEEP_BATCH_FAULTS_H
#define SHEEP_BATCH_FAULTS_H

#include <stdarg.h>

/* In InterfaceLib, but missing from the Multiverse headers. */
extern pascal OSErr NewGestaltValue(OSType selector, long value);

extern void sheep_batch_fault_panic(void);

static Boolean findNamedVolumeRoot(const char *target_name, Folder *out_root);

enum { kFaultSelector = 0x53624674 /* 'SbFt' */ };
typedef enum { FaultNone, FaultNoReply, FaultPanic, FaultRepeat, FaultSpin,
               FaultBusyHang, FaultHang } BatchFault;

static BatchFault g_fault = FaultNone;
static volatile unsigned long *g_pulse = NULL; /* The count, then the number of launches. */
static MPQueueID g_silent_q = NULL; /* Nothing is ever sent here. */

static void batch_fault_log(const char *format, ...)
{
    char line[160];
    Folder root;
    va_list args;
    LONGINT count;
    short ref = 0;
    int used = snprintf(line, sizeof(line), "%lu ", (unsigned long)TickCount());
    va_start(args, format);
    (void)vsnprintf(line + used, sizeof(line) - (size_t)used - 1u, format, args);
    va_end(args);
    strcat(line, "\r");
    count = (LONGINT)strlen(line);
    if (!findNamedVolumeRoot("BatchWork", &root)) {
        return;
    }
    (void)HCreate(root.vol, root.id, (ConstStr255Param)"\pFaults.txt", 'ttxt', 'TEXT');
    if (HOpen(root.vol, root.id, (ConstStr255Param)"\pFaults.txt", fsRdWrPerm, &ref) == noErr) {
        (void)SetFPos(ref, fsFromLEOF, 0);
        (void)FSWrite(ref, &count, line);
        (void)FSClose(ref);
    }
}

static void batch_fault_log_pulse(const char *when)
{
    unsigned long first, start;
    if (g_pulse == NULL) {
        batch_fault_log("%s: no pulse memory", when);
        return;
    }
    first = *g_pulse;
    start = (unsigned long)TickCount();
    while ((unsigned long)TickCount() - start < 60UL) {
        g_mp.MPYield();
    }
    batch_fault_log("%s: pulse %lu then %lu, in flight %lu, app thread id same %d",
                    when, first, *g_pulse, (unsigned long)g_engine.in_flight_tasks,
                    g_mp.MPCurrentTaskID() == g_app_task);
}

/* Called at launch, before any worker of this launch exists. */
static void batch_fault_begin(void)
{
    long address = 0;
    snprintf(g_status, sizeof(g_status), "TEST BUILD: some inputs make a worker fail");
    if (!g_mp.ok || g_mp.MPCreateQueue(&g_silent_q) != noErr) {
        batch_fault_log("launched: no MP workers");
        return;
    }
    if (Gestalt(kFaultSelector, &address) == noErr) {
        g_pulse = (volatile unsigned long *)address;
        ++g_pulse[1];
        batch_fault_log_pulse("relaunched");
    } else {
        g_pulse = (volatile unsigned long *)NewPtrSysClear(2 * sizeof(*g_pulse));
        if (g_pulse != NULL) {
            g_pulse[1] = 1ul;
        }
        batch_fault_log("launched: gestalt err %d",
                        g_pulse ? (int)NewGestaltValue(kFaultSelector, (long)g_pulse) : memFullErr);
    }
}

static void batch_fault_choose(const char *name)
{
    const char *launch = strpbrk(name, "123456789");
    g_fault = (launch != NULL && (g_pulse == NULL || (unsigned long)(*launch - '0') != g_pulse[1]))
                                         ? FaultNone :
              strstr(name, "noreply")    ? FaultNoReply :
              strstr(name, "panic")      ? FaultPanic :
              strstr(name, "repeat")     ? FaultRepeat :
              strstr(name, "spin")       ? FaultSpin :
              strstr(name, "busyhang")   ? FaultBusyHang :
              strstr(name, "hang")       ? FaultHang : FaultNone;
}

static int batch_fault_refuses_to_stop(void)
{
    int refuse = g_fault == FaultHang || g_fault == FaultBusyHang;
    batch_fault_log_pulse(refuse ? "refusing" : "stopping");
    return refuse;
}

/* Runs in the worker task, so it must not call the Toolbox. */
static void batch_fault_in_worker(const BatchTileTask *t)
{
    if (t->tile_idx != 0u) {
        return;
    }
    switch (g_fault) {
    case FaultNoReply:
        g_mp.MPExit(0);
        break;
    case FaultPanic:
        sheep_batch_fault_panic();
        break;
    case FaultRepeat:
        for (int i = 0; i < 2; ++i) {
            (void)g_mp.MPNotifyQueue(g_reply_q, (void *)(uintptr_t)t->job_id,
                                     (void *)(uintptr_t)t->tile_idx, (void *)BATCH_OK);
        }
        break;
    case FaultSpin:
    case FaultBusyHang:
        for (;;) {
            ++*g_pulse;
        }
    case FaultHang:
        for (;;) {
            void *p1, *p2, *p3;
            ++*g_pulse;
            (void)g_mp.MPWaitOnQueue(g_silent_q, &p1, &p2, &p3, 10 /* milliseconds */);
        }
    case FaultNone:
        break;
    }
}

#endif /* SHEEP_BATCH_FAULTS_H */
